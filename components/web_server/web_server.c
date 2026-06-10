/* Simple HTTP + SSL Server Example
   This example code is in the Public Domain (or CC0 licensed, at your option.)
   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <sys/param.h>
#include <sys/unistd.h>
#include <sys/stat.h>
#include <dirent.h>
#include <errno.h>

#include <esp_log.h>
#include "esp_err.h"
#include "esp_ota_ops.h"

#include "esp_vfs.h"
#include "esp_netif.h"
#include "wifi_sta.h"
#include "logger.h"
#include <esp_http_server.h>
#include "freertos/timers.h"
#include "freertos/event_groups.h"

int8_t flash_status = 0;
bool ota_updating = false;

EventGroupHandle_t reboot_event_group=NULL;
const int REBOOT_BIT = BIT0;

//static esp_err_t get_get_handler(httpd_req_t *req);

static esp_err_t websocket_msg_handler(httpd_req_t *req);

static httpd_handle_t server = NULL;

/* Max length a file path can have on storage */
#define FILE_PATH_MAX (ESP_VFS_PATH_MAX + CONFIG_SPIFFS_OBJ_NAME_LEN)

/* Max size of an individual file. Make sure this
 * value is same as that set in upload_script.html */
#define MAX_FILE_SIZE   (20*1024*1024) // 20 MB
#define MAX_FILE_SIZE_STR "20MB"

/* Scratch buffer size */
#define SCRATCH_BUFSIZE  64 * 1024L

struct file_server_data {
    /* Base path of file storage */
    char base_path[ESP_VFS_PATH_MAX + 1];

    /* Scratch buffer for temporary storage during file transfer */
    char scratch[SCRATCH_BUFSIZE];
};

static const char *TAG = "web_server";

/*****************************************************
 
	systemRebootTask()
 
	NOTES: This had to be a task because the web page needed
			an ack back. So i could not call this in the handler
 
 *****************************************************/
void systemRebootTask(void * parameter)
{

    ESP_LOGI("OTA", "Starting systemRebootTask");
	
	for (;;)
	{
		// Wait here until the bit gets set for reboot
		EventBits_t staBits = xEventGroupWaitBits(reboot_event_group, REBOOT_BIT, pdTRUE, pdFALSE, portMAX_DELAY);
		
		// Did portMAX_DELAY ever timeout, not sure so lets just check to be sure
		if ((staBits & REBOOT_BIT) != 0)
		{
			ESP_LOGI("OTA", "Reboot Command, Restarting");
			vTaskDelay(pdMS_TO_TICKS(2000));
			esp_restart();
		}
	}
}

char ledJSON[200];
esp_err_t OTA_update_status_handler(httpd_req_t *req)
{
	const esp_partition_t *it_partition = esp_ota_get_running_partition();

//	ESP_LOGI("OTA", "Status Requested");

    esp_app_desc_t app_info;

    if (esp_ota_get_partition_description(it_partition, &app_info) != ESP_OK) return ESP_FAIL;

	sprintf(ledJSON, "{\"status\":%d,\"version\":\"%s\",\"compile_time\":\"%s\",\"compile_date\":\"%s\"}", flash_status, app_info.version, app_info.time, app_info.date);
	httpd_resp_set_type(req, "application/json");
	httpd_resp_send(req, ledJSON, strlen(ledJSON));
	
	// This gets set when upload is complete
	if (flash_status == 1)
	{
		// We cannot directly call reboot here because we need the 
		// browser to get the ack back. 
		xEventGroupSetBits(reboot_event_group, REBOOT_BIT);		
	}

	return ESP_OK;
}


/* Handler to redirect incoming GET request for /index.html to /
 * This can be overridden by uploading file with same name */
static esp_err_t index_html_get_handler(httpd_req_t *req)
{
    struct stat file_stat;
    const char name[]="/web/index.htm";
    char index_file[30];

    strcpy(index_file,get_basepath());
    strcat(index_file,name);
    if (stat(index_file, &file_stat) == -1) {
        strcpy(index_file,name);
        strcat(index_file,"l");
    } else strcpy(index_file,name);
    httpd_resp_set_status(req, "307 Temporary Redirect");
    httpd_resp_set_hdr(req, "Location", index_file);
    httpd_resp_send(req, NULL, 0);  // Response body can be empty
    return ESP_OK;
}

/* Handler to respond with an icon file embedded in flash.
 * Browsers expect to GET website icon at URI /favicon.ico.
 * This can be overridden by uploading file with same name */
static esp_err_t favicon_get_handler(httpd_req_t *req)
{
    extern const unsigned char favicon_ico_start[] asm("_binary_favicon_ico_start");
    extern const unsigned char favicon_ico_end[]   asm("_binary_favicon_ico_end");
    const size_t favicon_ico_size = (favicon_ico_end - favicon_ico_start);
    httpd_resp_set_type(req, "image/x-icon");
    httpd_resp_send(req, (const char *)favicon_ico_start, favicon_ico_size);
    return ESP_OK;
}

/* Send HTTP response with a run-time generated html consisting of
 * a list of all files and folders under the requested path.
 * In case of SPIFFS this returns empty list when path is any
 * string other than '/', since SPIFFS doesn't support directories */
static esp_err_t http_resp_dir_html(httpd_req_t *req, const char *dirpath)
{
    char *entrypath;
    char entrysize[16];
    char *entrytype,*tbuffer;
    struct dirent *entry;
    struct stat entry_stat;
    const size_t dirpath_len = strlen(dirpath);

    entrypath = GET_MEM(FILE_PATH_MAX);
    if (!entrypath) {
        ESP_LOGE(TAG, "Failed to allocate memory for entrypath buffer");
        return ESP_ERR_NO_MEM;
    }  

	tbuffer = GET_MEM(128U);
	if (tbuffer==NULL) {
        free(entrypath);
        ESP_LOGE(TAG, "Failed to allocate memory for tbuffer buffer");
        return ESP_ERR_NO_MEM;
	}

    /* Retrieve the base path of file storage to construct the full path */
    strcpy(entrypath,dirpath);  
    *(entrypath+dirpath_len-1)=0;
    ESP_LOGI(TAG, "Opendir dir : %s", entrypath);
    DIR *dir = opendir(entrypath);


    /* Retrieve the base path of file storage to construct the full path */
    //strlcpy(entrypath, dirpath, sizeof(entrypath));

    if (!dir) {
        ESP_LOGE(TAG, "Failed to stat dir : %s", entrypath);
        /* Respond with 404 Not Found */
        httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "Directory does not exist");
        free(tbuffer);        
        free(entrypath);        
        return ESP_FAIL;
    }

    /* Send HTML file header */
    httpd_resp_sendstr_chunk(req, "<!DOCTYPE html><html><body>");

    /* Get handle to embedded file upload script */
    extern const unsigned char upload_script_start[] asm("_binary_upload_script_html_start");
    extern const unsigned char upload_script_end[]   asm("_binary_upload_script_html_end");
    const size_t upload_script_size = (upload_script_end - upload_script_start);

    /* Add file upload form and script which on execution sends a POST request to /upload */
    httpd_resp_send_chunk(req, (const char *)upload_script_start, upload_script_size);

    /* Send file-list table definition and column labels */
    httpd_resp_sendstr_chunk(req,
        "<table class=\"fixed\" border=\"1\">"
        "<col width=\"800px\" /><col width=\"300px\" /><col width=\"300px\" /><col width=\"100px\" />"
        "<thead><tr><th>Name</th><th>Date</th><th>Type</th><th>Size (Bytes)</th><th>Delete</th></tr></thead>"
        "<tbody>");

    /* Iterate over all files / folders and fetch their names and sizes */
    while ((entry = readdir(dir)) != NULL) {
        struct tm *tm_info;        
        entrytype = (entry->d_type == DT_DIR ? "directory" : "file");

        strcpy(entrypath,dirpath);  
        strcat(entrypath, entry->d_name);
        if (stat(entrypath, &entry_stat) == -1) {
            ESP_LOGE(TAG, "Failed to stat %s : %s", entrytype, entrypath);
            continue;
        }

        tm_info = localtime(&entry_stat.st_mtime);
        utc_to_tz(tm_info);					
        strftime(tbuffer, 80, "%d/%m/%Y %R", tm_info);

        sprintf(entrysize, "%ld", entry_stat.st_size);
        strcpy(entrypath,entry->d_name);
        str_lower(entrypath);
        ESP_LOGI(TAG, "Found %s : %s (%s bytes)", entrytype, entrypath, entrysize);

        /* Send chunk of HTML file containing table entries with file name and size */
        httpd_resp_sendstr_chunk(req, "<tr><td><a href=\"");
        httpd_resp_sendstr_chunk(req, req->uri);      
        httpd_resp_sendstr_chunk(req, entrypath);
        if (entry->d_type == DT_DIR) {
            httpd_resp_sendstr_chunk(req, "/");
        }
        httpd_resp_sendstr_chunk(req, "\">");
        httpd_resp_sendstr_chunk(req, entrypath);
        httpd_resp_sendstr_chunk(req, "</a></td><td>");
        httpd_resp_sendstr_chunk(req, tbuffer);
        httpd_resp_sendstr_chunk(req, "</td><td>");         
        httpd_resp_sendstr_chunk(req, entrytype);
        httpd_resp_sendstr_chunk(req, "</td><td>");
        httpd_resp_sendstr_chunk(req, entrysize);
        httpd_resp_sendstr_chunk(req, "</td><td>");
        httpd_resp_sendstr_chunk(req, "<form method=\"post\" action=\"/delete");
        httpd_resp_sendstr_chunk(req, req->uri);
        httpd_resp_sendstr_chunk(req, entrypath);
        httpd_resp_sendstr_chunk(req, "\"><button type=\"submit\">Delete</button></form>");
        httpd_resp_sendstr_chunk(req, "</td></tr>\n");
    }
    closedir(dir);

    /* Finish the file list table */
    httpd_resp_sendstr_chunk(req, "</tbody></table>");

    /* Send remaining chunk of HTML file to complete it */
    httpd_resp_sendstr_chunk(req, "</body></html>");

    /* Send empty chunk to signal HTTP response completion */
    httpd_resp_sendstr_chunk(req, NULL);
    free(tbuffer);
    free(entrypath);
    return ESP_OK;
}

#define IS_FILE_EXT(filename, ext) \
    (strcasecmp(&filename[strlen(filename) - sizeof(ext) + 1], ext) == 0)

/* Set HTTP response content type according to file extension */
static esp_err_t set_content_type_from_file(httpd_req_t *req, const char *filename)
{
    if (IS_FILE_EXT(filename, ".pdf")) {
        return httpd_resp_set_type(req, "application/pdf");
    } else if (IS_FILE_EXT(filename, ".html") || IS_FILE_EXT(filename, ".htm")) {
        return httpd_resp_set_type(req, "text/html");
    } else if (IS_FILE_EXT(filename, ".jpeg") || IS_FILE_EXT(filename, ".jpg")) {
        return httpd_resp_set_type(req, "image/jpeg");
    } else if (IS_FILE_EXT(filename, ".ico")) {
        return httpd_resp_set_type(req, "image/x-icon");
    } else if (IS_FILE_EXT(filename, ".png")) {
        return httpd_resp_set_type(req, "image/png");
    } else if (IS_FILE_EXT(filename, ".js")) {
        return httpd_resp_set_type(req, "text/javascript");
    } else if (IS_FILE_EXT(filename, ".css")) {
        return httpd_resp_set_type(req, "text/css");
    }

    /* This is a limited set only */
    /* For any other type always set as plain text */
    return httpd_resp_set_type(req, "text/plain");
}

/* Copies the full path into destination buffer and returns
 * pointer to path (skipping the preceding base path) */
static const char* get_path_from_uri(char *dest, const char *base_path, const char *uri, size_t destsize)
{
    const size_t base_pathlen = strlen(base_path);
    size_t pathlen = strlen(uri);

    ESP_LOGI(TAG,"get_path_from_uri: %s",uri);

    const char *quest = strchr(uri, '?');
    if (quest) {
        pathlen = MIN(pathlen, quest - uri);
    }
    const char *hash = strchr(uri, '#');
    if (hash) {
        pathlen = MIN(pathlen, hash - uri);
    }

    if (base_pathlen + pathlen + 1 > destsize) {
        /* Full path string won't fit into destination buffer */
        return NULL;
    }

    /* Construct full path (base + path) */
    strcpy(dest, base_path);
    strlcpy(dest + base_pathlen, uri, pathlen + 1);

    /* Return pointer to path, skipping the base */
    return dest + base_pathlen;
}

/* Handler to download a file kept on the server */
static esp_err_t download_get_handler(httpd_req_t *req)
{
    FILE *fd = NULL;
    struct stat file_stat;
    char *filepath;     

    filepath = GET_MEM(FILE_PATH_MAX);
    if (!filepath)
    {
        ESP_LOGE(TAG, "Failed to allocate memory for filepath buffer");
        return ESP_ERR_NO_MEM;
    }

    const char *filename = get_path_from_uri(filepath, ((struct file_server_data *)req->user_ctx)->base_path,
                                             req->uri, FILE_PATH_MAX);
    if (!filename) {
        ESP_LOGE(TAG, "Filename is too long");
        /* Respond with 500 Internal Server Error */
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Filename too long");
        free(filepath);
        return ESP_FAIL;
    }
    flash_status = 0;
    ESP_LOGI(TAG,"Request file %s.",filename);

    if ((strcmp(filename, "/") == 0)) {
        return index_html_get_handler(req);
    } else if (*(filename+strlen(filename)-1) == '/') {
            return http_resp_dir_html(req,filepath);
    } else if (stat(filepath, &file_stat) == -1) {
        /* If file not present on SPIFFS check if URI
         * corresponds to one of the hardcoded paths */
        if (strcmp(req->uri, "/favicon.ico") == 0) {
            free(filepath);            
            return favicon_get_handler(req);
        } else if (strcmp(filename, "/ham_msg") == 0) {
            ESP_LOGE(TAG, "Detected entry point.");
            free(filepath);            
            return websocket_msg_handler(req);
        }

        ESP_LOGE(TAG, "Failed to stat file : %s", filepath);
        /* Respond with 404 Not Found */
        httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "File does not exist");
        free(filepath);
        return ESP_FAIL;
    }

    fd = fopen(filepath, "r");
    if (!fd) {
        ESP_LOGE(TAG, "Failed to read existing file : %s", filepath);
        /* Respond with 500 Internal Server Error */
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to read existing file");
        free(filepath);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Sending file : %s (%ld bytes)...", filename, file_stat.st_size);
    set_content_type_from_file(req, filename);

    /* Retrieve the pointer to scratch buffer for temporary storage */
    char *chunk = ((struct file_server_data *)req->user_ctx)->scratch;
    size_t chunksize;
    do {
        /* Read file in chunks into the scratch buffer */
        chunksize = fread(chunk, 1, SCRATCH_BUFSIZE, fd);

        if (chunksize > 0) {
            /* Send the buffer contents as HTTP response chunk */
            if (httpd_resp_send_chunk(req, chunk, chunksize) != ESP_OK) {
                fclose(fd);
                ESP_LOGE(TAG, "File sending failed!");
                /* Abort sending file */
                httpd_resp_sendstr_chunk(req, NULL);
                /* Respond with 500 Internal Server Error */
                httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to send file");
               return ESP_FAIL;
           }
        }

        /* Keep looping till the whole file is sent */
    } while (chunksize != 0);

    /* Close file after sending complete */
    fclose(fd);
    ESP_LOGI(TAG, "File sending complete");

    /* Respond with an empty chunk to signal HTTP response completion */
#ifdef CONFIG_EXAMPLE_HTTPD_CONN_CLOSE_HEADER
    httpd_resp_set_hdr(req, "Connection", "close");
#endif
    httpd_resp_send_chunk(req, NULL, 0);
    free(filepath);
    return ESP_OK;
}

/* Handler to upload a file onto the server */
static esp_err_t upload_post_handler(httpd_req_t *req)
{
    FILE *fd = NULL;
    struct stat file_stat;
    char *filepath;
    int i; 

    filepath = GET_MEM(FILE_PATH_MAX);
    if (!filepath)
    {
        ESP_LOGE(TAG, "Failed to allocate memory for filepath buffer");
        return ESP_ERR_NO_MEM;
    }      

    /* Skip leading "/upload" from URI to get filename */
    /* Note sizeof() counts NULL termination hence the -1 */
    const char *filename = get_path_from_uri(filepath, ((struct file_server_data *)req->user_ctx)->base_path,
                                             req->uri + sizeof("/upload") - 1, FILE_PATH_MAX);
    if (!filename) {
        /* Respond with 500 Internal Server Error */
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Filename too long");
        free(filepath);
        return ESP_FAIL;
    }

    char *p = (char *)filename;
    ESP_LOGI(TAG, "Uploading file : %s", filename);

    for (i=0; *p && i<50; ++p)
        *p = tolower(*p);
    ESP_LOGI(TAG, "Uploading file : %s", filename);            

    /* Filename cannot have a trailing '/' */
    if (filename[strlen(filename) - 1] == '/') {
        ESP_LOGE(TAG, "Invalid filename : %s", filename);
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Invalid filename");
        free(filepath);
        return ESP_FAIL;
    }

    if (stat(filepath, &file_stat) == 0) {
        ESP_LOGE(TAG, "File already exists : %s", filepath);
        /* Respond with 400 Bad Request */
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "File already exists");
        free(filepath);
        return ESP_FAIL;
    }

    /* File cannot be larger than a limit */
    if (req->content_len > MAX_FILE_SIZE) {
        ESP_LOGE(TAG, "File too large : %d bytes", req->content_len);
        /* Respond with 400 Bad Request */
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST,
                            "File size must be less than "
                            MAX_FILE_SIZE_STR "!");
        /* Return failure to close underlying connection else the
         * incoming file content will keep the socket busy */
        free(filepath);
        return ESP_FAIL;
    }

    fd = fopen(filepath, "w");
    if (!fd) {
        ESP_LOGE(TAG, "Failed to create file : %s", filepath);
        /* Respond with 500 Internal Server Error */
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to create file");
        free(filepath);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Receiving file : %s...", filename);

    /* Retrieve the pointer to scratch buffer for temporary storage */
    char *buf = ((struct file_server_data *)req->user_ctx)->scratch;
    int received;

    /* Content length of the request gives
     * the size of the file being uploaded */
    int remaining = req->content_len;

    while (remaining > 0) {

        ESP_LOGI(TAG, "Remaining size : %d", remaining);
        /* Receive the file part by part into a buffer */
        if ((received = httpd_req_recv(req, buf, MIN(remaining, SCRATCH_BUFSIZE))) <= 0) {
            if (received == HTTPD_SOCK_ERR_TIMEOUT) {
                /* Retry if timeout occurred */
                continue;
            }

            /* In case of unrecoverable error,
             * close and delete the unfinished file*/
            fclose(fd);
            unlink(filepath);

            ESP_LOGE(TAG, "File reception failed!");
            /* Respond with 500 Internal Server Error */
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to receive file");
            free(filepath);
            return ESP_FAIL;
        }

        /* Write buffer content to file on storage */
        if (received && (received != fwrite(buf, 1, received, fd))) {
            /* Couldn't write everything to file!
             * Storage may be full? */
            fclose(fd);
            unlink(filepath);

            ESP_LOGE(TAG, "File write failed!");
            /* Respond with 500 Internal Server Error */
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to write file to storage");
            free(filepath);
            return ESP_FAIL;
        }

        /* Keep track of remaining size of
         * the file left to be uploaded */
        remaining -= received;
    }

    /* Close file upon upload completion */
    fclose(fd);
    ESP_LOGI(TAG, "File reception complete");

    /* Redirect onto root to see the updated file list */
    httpd_resp_set_status(req, "303 See Other");
    strcpy(filepath,filename);

    i=strlen(filepath);
    while ((*(filepath+i) != '/') && (i>0)) i--;
    *(filepath+i+1)=0;
    httpd_resp_set_hdr(req, "Location", filepath);
#ifdef CONFIG_EXAMPLE_HTTPD_CONN_CLOSE_HEADER
    httpd_resp_set_hdr(req, "Connection", "close");
#endif
    httpd_resp_sendstr(req, "File uploaded successfully");
    free(filepath);
    return ESP_OK;
}

/* Handler to delete a file from the server */
static esp_err_t delete_post_handler(httpd_req_t *req)
{
    struct stat file_stat;
    char *filepath;

    filepath = GET_MEM(FILE_PATH_MAX);
    if (!filepath)
    {
        ESP_LOGE(TAG, "Failed to allocate memory for ota buffer");
        return ESP_ERR_NO_MEM;
    }

    /* Skip leading "/delete" from URI to get filename */
    /* Note sizeof() counts NULL termination hence the -1 */
    const char *filename = get_path_from_uri(filepath, ((struct file_server_data *)req->user_ctx)->base_path,
                                             req->uri  + sizeof("/delete") - 1, FILE_PATH_MAX);

    if (!filename) {
        /* Respond with 500 Internal Server Error */
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Filename too long");
        free(filepath);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Deleting file : %s, filepath: %s.", filename,filepath);
    /* Filename cannot have a trailing '/' */
    if (filename[strlen(filename) - 1] == '/') {
        ESP_LOGE(TAG, "Invalid filename : %s", filename);
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Invalid filename");
        free(filepath);
        return ESP_FAIL;
    }

    if (stat(filepath, &file_stat) == -1) {
        ESP_LOGE(TAG, "File does not exist : %s", filename);
        /* Respond with 400 Bad Request */
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "File does not exist");
        free(filepath);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Deleting file : %s", filename);
    /* Delete file */
    unlink(filepath);

    /* Redirect onto root to see the updated file list */
    httpd_resp_set_status(req, "303 See Other");
    strcpy(filepath,filename);
    int i=strlen(filepath);
    while ((*(filepath+i) != '/') && (i>0)) i--;
    *(filepath+i+1)=0;
    httpd_resp_set_hdr(req, "Location", filepath);
#ifdef CONFIG_EXAMPLE_HTTPD_CONN_CLOSE_HEADER
    httpd_resp_set_hdr(req, "Connection", "close");
#endif
    httpd_resp_sendstr(req, "File deleted successfully");
    free(filepath);
    return ESP_OK;
}

/*
 * @brief Struct with information to uniquely identify a websocket
 */
struct websock_instance {
  httpd_handle_t handle;
  int descriptor;
};

// Websocket instance for browser joystick client
static struct websock_instance sHamMsgSender;

// // Amount of time to wait before declaring sHamMsgSender inactive
//static TickType_t tWebsockTimeoutPeriod = pdMS_TO_TICKS(2000);

// // Timer watching for sHamMsgSender inactivity
//static TimerHandle_t xWebsockTimeout;

#define readBufSize 1024*2
static char readBuf[readBufSize];


/*
 * @brief WebSocket has been closed, clean up associated data structures
 * @param context Unused here, but had to be nonzero for this callback to be called upon socket close
 */
void socket_close_cleanup(void* context)
{
  ESP_LOGI(TAG, "Lost our ws handler.");
  sHamMsgSender.handle = NULL;
  sHamMsgSender.descriptor = 0;
//   if (pdPASS != xTimerStop(xWebsockTimeout, 0)) {
//     ESP_LOGE(TAG, "Failed to stop websock timeout timer");
//   }
}

/*
 * @brief Send a control frame to close joystick client WebSocket
 * @param arg Unused
 */
// static void vWebsockClose(void *arg)
// {
//   httpd_ws_frame_t ws_frame = {
//     .final = true,
//     .fragmented = false,
//     .type = HTTPD_WS_TYPE_CLOSE,
//     .payload = NULL,
//     .len = 0
//   };
//   ESP_LOGI(TAG, "vWebsockClose.");
//   ESP_ERROR_CHECK(httpd_ws_send_frame_async(
//     sHamMsgSender.handle, sHamMsgSender.descriptor, &ws_frame ));
// }

/*
 * @brief Queues action to close joystick client websocket when inactivity timer triggers
 */
// static void vWebsockTimeoutCallback( TimerHandle_t xTimer)
// {
//   ESP_LOGI(TAG, "Timeout on websocket.");
//   ESP_ERROR_CHECK(httpd_queue_work(sHamMsgSender.handle, vWebsockClose, NULL));
// }

// extern hf_state_t* trx;
// extern SemaphoreHandle_t write_out;
// extern SemaphoreHandle_t change;

esp_err_t ws_send(char *buf) {
httpd_ws_frame_t ws_frame = {
    .final = true,
    .fragmented = false,
    .type = HTTPD_WS_TYPE_TEXT,
    .payload = (uint8_t*)buf,
    .len = strlen(buf)+1
    };         
 //   ESP_LOGI(TAG, "Enviado: %s.",buf);
    return httpd_ws_send_frame_async(sHamMsgSender.handle, sHamMsgSender.descriptor, &ws_frame );
}

esp_err_t ws_send_binary(char *buf, int len) {
httpd_ws_frame_t ws_frame = {
    .final = true,
    .fragmented = false,
    .type = HTTPD_WS_TYPE_BINARY,
    .payload = (uint8_t*)buf,
    .len = len
    }; 

    if(sHamMsgSender.handle==NULL) return ESP_OK;        
 //   ESP_LOGI(TAG, "Enviado: %s.",buf);
    return httpd_ws_send_frame_async(sHamMsgSender.handle, sHamMsgSender.descriptor, &ws_frame );
}

esp_err_t (*ws_action)(char *);

/*
 * @brief URI handler for WebSocket /ws
 */
static esp_err_t websocket_msg_handler(httpd_req_t *req)
{

    if (req->method == HTTP_GET) {
        // This clause was copied from example, but I never see this message in logs
        ESP_LOGI(TAG, "Handshake done, the new connection was opened");
        return ESP_OK;
    }

    if (sHamMsgSender.handle == NULL) {
        // We didn't have a WebSocket sender before, now we do. Set up notification so
        // we know when it goes away.
        ESP_LOGI(TAG, "Have a new ham_msg sender.");
        sHamMsgSender.handle = req->handle;
        sHamMsgSender.descriptor = httpd_req_to_sockfd(req);
        req->sess_ctx = (void*)1; // Set to nonzero otherwise free_ctx won't get called.
        req->free_ctx = socket_close_cleanup;

        // if (pdPASS != xTimerStart(xWebsockTimeout, 0)) {
        // ESP_LOGE(TAG, "Failed to start websock timeout timer");
        // return ESP_FAIL;
        // }
            
    } else if (sHamMsgSender.handle != req->handle ||
                sHamMsgSender.descriptor != httpd_req_to_sockfd(req)) {
        ESP_LOGI(TAG, "Already have ws sender, reject connection attempt.");
        return ESP_FAIL;
    }
    // Read websocket data
    httpd_ws_frame_t ws_pkt;
    memset(&ws_pkt, 0, sizeof(httpd_ws_frame_t));
    ws_pkt.type = HTTPD_WS_TYPE_TEXT;
    ws_pkt.payload = (uint8_t*)readBuf;
    ESP_ERROR_CHECK(httpd_ws_recv_frame(req, &ws_pkt, readBufSize));
    if (ws_pkt.len < readBufSize) {
        readBuf[ws_pkt.len] = 0; // null termination
        ws_action(readBuf);
    } else {
         ESP_LOGI(TAG, "Ignoring oversized WebSocket packet");
    }

    // if (pdPASS != xTimerReset(xWebsockTimeout, 0)) {
    // ESP_LOGE(TAG, "Failed to reset websock timeout timer");
//    return ESP_FAIL;
//    }

  return ESP_OK;
}

char ota_buff[1024];

esp_err_t OTA_update_post_handler(httpd_req_t *req)
{
	esp_ota_handle_t ota_handle; 
	int content_length = req->content_len;
	int content_received = 0;
	int recv_len;
	bool is_req_body_started = false;
	const esp_partition_t *update_partition = esp_ota_get_next_update_partition(NULL);

	// Unsucessful Flashing
	flash_status = -1;
    ota_updating = true;	
    
	do {
		/* Read the data for the request */
		if ((recv_len = httpd_req_recv(req, ota_buff, MIN(content_length, sizeof(ota_buff)))) < 0)  {
			if (recv_len == HTTPD_SOCK_ERR_TIMEOUT) {
				ESP_LOGI("OTA", "Socket Timeout");
				/* Retry receiving if timeout occurred */
				continue;
			}
			ESP_LOGI("OTA", "OTA Other Error %d", recv_len);
			return ESP_FAIL;
		}

	//	ESP_LOGI("OTA", "OTA RX: %d of %d\r", content_received, content_length);
		
	    // Is this the first data we are receiving
		// If so, it will have the information in the header we need. 
		if (!is_req_body_started) {
			is_req_body_started = true;
			
			// Lets find out where the actual data staers after the header info		
			char *body_start_p = strstr(ota_buff, "\r\n\r\n") + 4;	
			int body_part_len = recv_len - (body_start_p - ota_buff);
			
	//		int body_part_sta = recv_len - body_part_len;
	//		ESP_LOGI("OTA", "OTA File Size: %d : Start Location:%d - End Location:%d\r\n", content_length, body_part_sta, body_part_len);
	//		ESP_LOGI("OTA", "OTA File Size: %d\r\n", content_length);

			esp_err_t err = esp_ota_begin(update_partition, OTA_SIZE_UNKNOWN, &ota_handle);
			if (err != ESP_OK)
			{
				ESP_LOGI("OTA", "Error With OTA Begin, Cancelling OTA\r\n");
				return ESP_FAIL;
			}

			// else
			// {
			// 	ESP_LOGI("OTA", "Writing to partition subtype %d at offset 0x%x\r\n", update_partition->subtype, update_partition->address);
			// }

			// Lets write this first part of data out
			esp_ota_write(ota_handle, body_start_p, body_part_len);
		} else {
			// Write OTA data
			esp_ota_write(ota_handle, ota_buff, recv_len);
			
			content_received += recv_len;
		}
 
	} while ((recv_len > 0) && (content_received < content_length));

	// End response
	//httpd_resp_send_chunk(req, NULL, 0);

	
	if (esp_ota_end(ota_handle) == ESP_OK) {
		// Lets update the partition
		if(esp_ota_set_boot_partition(update_partition) == ESP_OK) {
			//const esp_partition_t *boot_partition = esp_ota_get_boot_partition();

			// Webpage will request status when complete 
			// This is to let it know it was successful
			flash_status = 1;
		
			// ESP_LOGI("OTA", "Next boot partition subtype %d at offset 0x%x", boot_partition->subtype, boot_partition->address);
			// ESP_LOGI("OTA", "Please Restart System...");
		} else ESP_LOGI("OTA", "\r\n\r\n !!! Flashed Error !!!");		
	} else ESP_LOGI("OTA", "\r\n\r\n !!! OTA End Error !!!");
	
	return ESP_OK;

}


static esp_err_t start_webserver(void)
{
    //httpd_handle_t server = NULL;
    static struct file_server_data *server_data = NULL;

    /* Allocate memory for server data */
    server_data = calloc(1, sizeof(struct file_server_data));
    if (!server_data) {
        ESP_LOGE(TAG, "Failed to allocate memory for server data");
        return ESP_ERR_NO_MEM;
    }

  // Initialize structure tracking websocket to client
  sHamMsgSender.handle = NULL;
  sHamMsgSender.descriptor = 0;

  // Create timer watching for inactive websocket
//   xWebsockTimeout = xTimerCreate("Websock Timeout", tWebsockTimeoutPeriod,
//     pdFALSE, 0, vWebsockTimeoutCallback);
//   if (NULL==xWebsockTimeout) {
//     ESP_LOGE(TAG, "Failed to create websock timeout timer");
//     vTaskDelete(NULL);
//   }

    strlcpy(server_data->base_path, get_basepath(),
            sizeof(server_data->base_path));
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();

    config.stack_size = 8192;
    config.max_uri_handlers = 10;
    /* Use the URI wildcard matching function in order to
     * allow the same handler to respond to multiple different
     * target URIs which match the wildcard scheme */
    config.uri_match_fn = httpd_uri_match_wildcard;            

    // Start the httpd server
    ESP_LOGI(TAG, "Starting server");

    // extern const unsigned char cacert_pem_start[] asm("_binary_cacert_pem_start");
    // extern const unsigned char cacert_pem_end[]   asm("_binary_cacert_pem_end");
    // config.cacert_pem = cacert_pem_start;
    // config.cacert_len = cacert_pem_end - cacert_pem_start;

    // extern const unsigned char prvtkey_pem_start[] asm("_binary_prvtkey_pem_start");
    // extern const unsigned char prvtkey_pem_end[]   asm("_binary_prvtkey_pem_end");
    // config.prvtkey_pem = prvtkey_pem_start;
    // config.prvtkey_len = prvtkey_pem_end - prvtkey_pem_start;

    esp_err_t ret = httpd_start(&server, &config);
    if (ESP_OK != ret) {
        esp_err_to_name_r(ret,readBuf,sizeof(readBuf));
        ESP_LOGI(TAG, "Error starting server!: %s",readBuf);
        return ret;
    }

    httpd_uri_t file_download = {
        .uri       = "/",  // Match all URIs of type /path/to/file
        .method    = HTTP_GET,
        .handler   = download_get_handler,
        .user_ctx  = server_data,    // Pass server data as context
        .is_websocket = true        
    };
    httpd_register_uri_handler(server, &file_download); 

    httpd_uri_t file_download1 = {
        .uri       = "/web/*",  // Match all URIs of type /path/to/file
        .method    = HTTP_GET,
        .handler   = download_get_handler,
        .user_ctx  = server_data    // Pass server data as context
    };    
    httpd_register_uri_handler(server, &file_download1); 

    httpd_uri_t file_download2 = {
        .uri       = "/data/*",  // Match all URIs of type /path/to/file
        .method    = HTTP_GET,
        .handler   = download_get_handler,
        .user_ctx  = server_data    // Pass server data as context
    };    
    httpd_register_uri_handler(server, &file_download2); 

    httpd_uri_t file_download3 = {
        .uri       = "/log/*",  // Match all URIs of type /path/to/file
        .method    = HTTP_GET,
        .handler   = download_get_handler,
        .user_ctx  = server_data    // Pass server data as context
    };    
    httpd_register_uri_handler(server, &file_download3); 

    httpd_uri_t file_download4 = {
        .uri       = "/favicon.ico",  // Match all URIs of type /path/to/file
        .method    = HTTP_GET,
        .handler   = download_get_handler,
        .user_ctx  = server_data    // Pass server data as context
    };
    httpd_register_uri_handler(server, &file_download4); 

    httpd_uri_t websocket_ham_msg = {
    .uri      = "/ws",
    .method   = HTTP_GET,
    .handler  = websocket_msg_handler,
    .user_ctx = NULL,
    .is_websocket = true
    };
    httpd_register_uri_handler(server, &websocket_ham_msg);

    /* URI handler for uploading files to server */
    httpd_uri_t file_upload = {
        .uri       = "/upload/*",   // Match all URIs of type /upload/path/to/file
        .method    = HTTP_POST,
        .handler   = upload_post_handler,
        .user_ctx  = server_data    // Pass server data as context
    };
    httpd_register_uri_handler(server, &file_upload);

    /* URI handler for deleting files from server */
    httpd_uri_t file_delete = {
        .uri       = "/delete/*",   // Match all URIs of type /delete/path/to/file
        .method    = HTTP_POST,
        .handler   = delete_post_handler,
        .user_ctx  = server_data    // Pass server data as context
    };
    httpd_register_uri_handler(server, &file_delete);  

    httpd_uri_t OTA_status = {
        .uri = "/status",
        .method = HTTP_POST,
        .handler = OTA_update_status_handler,
        .user_ctx = NULL
    };    
    httpd_register_uri_handler(server, &OTA_status);

    httpd_uri_t OTA_update = {
        .uri = "/update",
        .method = HTTP_POST,
        .handler = OTA_update_post_handler,
        .user_ctx = NULL
    };    
    httpd_register_uri_handler(server, &OTA_update);

    return ESP_OK;
}

esp_err_t init_webserver(esp_err_t (*action)(char *))
{
    // static httpd_handle_t server = NULL;
    esp_err_t ret;

	ESP_LOGC(TAG, "Waiting to get WIFI");
    // espera a que la wifi este lista
    wifi_wait_until_conected();
	ESP_LOGC(TAG, "Connected to WIFI");

    ws_action = action;

    ret = start_webserver();
    if (ret == ESP_OK) ESP_LOGI(TAG,"Server started.");
    else ESP_LOGI(TAG,"Server failure.");       

	// Init the event group
	reboot_event_group = xEventGroupCreate();
	
	// Clear the bit
	xEventGroupClearBits(reboot_event_group, REBOOT_BIT);    
	// Need this task to spin up, see why in task
	xTaskCreate(&systemRebootTask, "rebootTask", 2048, NULL, 5, NULL); 

    return ret;    
}
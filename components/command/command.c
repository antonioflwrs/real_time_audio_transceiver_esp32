#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <time.h>
#include <sys/time.h>
#include <sys/unistd.h>
#include <errno.h>
#include <sys/fcntl.h>
#include <unistd.h>
#include <ctype.h>

#include "esp_nspiffs.h"
#include "esp_vfs.h"
#include "esp_log.h"

#include "command.h"
#include "logger.h"
#include "log_time.h"

char directory[80]="/";

const char msg_help[] = "----------- ESP32 CommandLine v1.3 -----------\n\r"\
								" Enabled commands:\n\r"\
								"  cat : It makes a ASCII dump of files.\n\r"\
								"  date : Changes system time, example: 2008-12-10:18:10.\n\r"\
								"  exit : exit the session.\n\r"\
								"  help : Lists all commands and descriptions.\n\r"\
								"  hd : It makes a hexadecimal dump of files.\n\r"\
								"  ls : Lists the main directory.\n\r"\
								"  ntp : Update data from Internet if possible.\n\r"\
								"  rm : Deletes files.\n\r"\
								"  st : List all task and their CPU ocupancy.\n\r";


const char msg_exit[] =	"Closing Connection..\n\r";
const char msg_dump[] =	"Dumping file..\n\r";
const char msg_del[] =	"Deleting file..\n\r";
const char msg_dir[] =	"Directory dump..\n\r";
const char no_cmd[] =	"Not recognized command: ";
const char str_err[] = "Cannot allocate memory.";
const char param_error[] =	"Param error, must be 8+3 format.";
const char no_sdcard[] =	"No SD Card Mounted.";
const char msg_dir_err[] =	"Couldn't open the directory: ";
const char msg_file_err[] =	"Couldn't open the file: ";
const char msg_print_err[] = "Couldn't print.";

struct node {
	cmd_node_t *next;
	char *cmd;
	char *msg_help;
	esp_err_t (*action)(char *,esp_err_t (*print)(char *));
};

#define TAG "command"

static cmd_node_t * lista=NULL;


esp_err_t cat_ascii(char *param,esp_err_t (*print)(char *)){
	FILE *fichero;
	char *buffer;
	char c[2];
	char cr[2];
	int i,ret;
	esp_err_t err;


	if (!Storage_active()) return print((char *)no_sdcard);	
    if (param==NULL) return print((char *)param_error);	
	else {
		buffer = GET_MEM(1500U);
		if (buffer==NULL) {
			return print((char *)str_err);
		}
	//	xSemaphoreTake(xSem_Log, portMAX_DELAY);
		strcpy(buffer,get_basepath());
		strcat(buffer,directory);		
		strcat(buffer,"/");
		strcat(buffer,param);
		print(buffer);
		if ((fichero = fopen(buffer, "rt"))) {
				strcpy(buffer,"");
				cr[0]=0x0D;cr[1]=0;			
				c[0]=0;c[1]=0;
				i=0;				
				do {
					ret=fgetc(fichero);
					if (ret==EOF) break;					
					c[0]=ret;
					strcat(buffer,c);					
					if (c[0]==0x0A) {strcat(buffer,cr);i+=2;}
					else i++;
					if (i>=1200U) {
						err=print(buffer);
						if (err!=ESP_OK) {
							ESP_LOGE(TAG, "%s",msg_print_err);
							fclose(fichero);							
							free(buffer);				
					//		xSemaphoreGive(xSem_Log);
							return ESP_FAIL;							
						}
						i=0;
						strcpy(buffer,"");
					}						
				} while(ret!=EOF);
				fclose(fichero);
				err=print(buffer);
				if (err!=ESP_OK) {
					ESP_LOGE(TAG, "%s",msg_print_err);
					free(buffer);				
			//		xSemaphoreGive(xSem_Log);
					return ESP_FAIL;							
				}				
		} else {
				print((char *)msg_file_err);
				print(buffer);
				print(".");
				free(buffer);				
		//		xSemaphoreGive(xSem_Log);
				return ESP_FAIL;
		}
  	}	
	free(buffer);
	return ESP_OK;
}

esp_err_t dump_hex(char *param,esp_err_t (*print)(char *)) {
	static char ascii[17];
	static char cad[20];
	char *buffer,*buffer2;
	size_t i, j,k, len;
	FILE *fichero;
	struct stat st;
	uint32_t size;
	esp_err_t err;

	if (!Storage_active()) {
		return print((char *)no_sdcard);
	}		
	if (param==NULL) {
		return print((char *)param_error);
	} else {
		buffer = GET_MEM(90U);
		if (buffer==NULL) {
			return print((char *)str_err);
		}		
		buffer2 = GET_MEM(90U);
		if (buffer2==NULL) {
			free(buffer);
			return print((char *)str_err);
		}		
		ascii[16] = '\0';	
		// Allocate TX buffer
		strcpy(buffer,get_basepath());
		strcat(buffer,directory);
		strcat(buffer,"/");		
		strcat(buffer,param);
	//	xSemaphoreTake(xSem_Log, portMAX_DELAY);
		if (stat(buffer, &st) == 0) {
			size = st.st_size;
			//Write size
			sprintf(buffer2, "File size: %ld bytes.\r\n",size);
			err = print(buffer2);
			if (err != ESP_OK) {
		//		xSemaphoreGive( xSem_Log );	  
				free(buffer);
				free(buffer2);			
				return err;
			}
			if ((fichero = fopen(buffer, "rb"))) {
				len=fread(buffer2,1,16U,fichero);
				k=0;				
				while (len>0) {
					sprintf(cad,"%06X  |  ",k);
					strcpy(buffer,cad);						
					for (i = 0; i < len; ++i) {
						sprintf(cad,"%02X ", buffer2[i]);
						strcat(buffer,cad);			
						if (buffer2[i] >= ' ' && buffer2[i] <= '~') 
							ascii[i % 16] = buffer2[i];
						else
							ascii[i % 16] = '.';
					}
					strcat(buffer," ");
					if (len==16U) {
						strcat(buffer,"|  ");
						strcat(buffer,ascii);
						strcat(buffer," \r\n");							
					} else {
						ascii[i % 16] = '\0';
						for (j = i; j < 16; ++j) {
							strcat(buffer,"   ");
						}
						strcat(buffer,"|  ");
						strcat(buffer,ascii);
						strcat(buffer," \r\n");		
					}						
					err = print(buffer);
					if (err != ESP_OK) {
		//				xSemaphoreGive( xSem_Log );
						free(buffer);
						free(buffer2);							 
						return err;
					}
					k+=len;
					len=fread(buffer2,1,16U,fichero);
				}
		//		xSemaphoreGive(xSem_Log);
		} else {
	//		xSemaphoreGive(xSem_Log);
			//ESP_LOGE(TAG, msg_file_err);
			print((char *)msg_file_err);
			print(buffer);
			print(".");
			free(buffer);
			free(buffer2);			
			return ESP_FAIL;
		}
	} else {
		print((char *)msg_file_err);
		print(buffer);
		print(".");
		free(buffer);
		free(buffer2);			
		return ESP_FAIL;
	}	
	}
	free(buffer);
	free(buffer2);	
	return ESP_OK;	
}

esp_err_t del_disk_file(char *param,esp_err_t (*print)(char *)){
	struct stat st;
	char *buffer;

	if (!Storage_active()) return print((char *)no_sdcard);
	if (param==NULL)
		return print((char *)param_error);
	else {
		buffer = GET_MEM(500U);
		if (buffer==NULL) {
			return print((char *)str_err);
		}
		if (strcmp(param, "*.*") == 0) {
			DIR *dp;
			struct dirent *ep;

			strcpy(buffer,get_basepath());
//			xSemaphoreTake(xSem_Log, portMAX_DELAY);
			dp = opendir (buffer);
			if (dp != NULL) {
				while ((ep = readdir (dp))) {
					strcpy(buffer,get_basepath());
					strcat(buffer,"/");
					strcat(buffer,ep->d_name);
					print("Deleting file: ");
					print(buffer);
					print(".\n\r");
					// Delete it if it exists
					if(unlink(buffer)!= 0) {
						strcat(buffer,"Deleting failed.\n\r");	
						print(buffer);										
					}
				}
				(void) closedir (dp);
//				xSemaphoreGive(xSem_Log);
			}
		} else {
//			xSemaphoreTake(xSem_Log, portMAX_DELAY);
			strcpy(buffer,get_basepath());
			strcat(buffer,directory);
			strcat(buffer,"/");			
			strcat(buffer,param);
			if (stat(buffer, &st) == 0) {
				print("Deleting file: ");
				print(buffer);
				print(".\n\r");
				// Delete it if it exists
				if(unlink(buffer)!= 0)
					print("Deleting failed.\n\r");
			} else {
				print("File don't exist: ");
				print(buffer);
				print(".\n\r");		
			}						
//			xSemaphoreGive( xSem_Log );
		}
	}
	free(buffer);
	return ESP_OK;
}

// fnmatch defines
#define	FNM_NOMATCH     1       // Match failed.
#define	FNM_NOESCAPE	0x01	// Disable backslash escaping.
#define	FNM_PATHNAME	0x02	// Slash must be matched by slash.
#define	FNM_PERIOD		0x04	// Period must be matched by period.
#define	FNM_LEADING_DIR	0x08	// Ignore /<tail> after Imatch.
#define	FNM_CASEFOLD	0x10	// Case insensitive search.
#define FNM_PREFIX_DIRS	0x20	// Directory prefixes of pattern match too.
#define	EOS	            '\0'

//-----------------------------------------------------------------------
static const char * rangematch(const char *pattern, char test, int flags)
{
  int negate, ok;
  char c, c2;

  /*
   * A bracket expression starting with an unquoted circumflex
   * character produces unspecified results (IEEE 1003.2-1992,
   * 3.13.2).  This implementation treats it like '!', for
   * consistency with the regular expression syntax.
   * J.T. Conklin (conklin@ngai.kaleida.com)
   */
  if ( (negate = (*pattern == '!' || *pattern == '^')) ) ++pattern;

  if (flags & FNM_CASEFOLD) test = tolower((unsigned char)test);

  for (ok = 0; (c = *pattern++) != ']';) {
    if (c == '\\' && !(flags & FNM_NOESCAPE)) c = *pattern++;
    if (c == EOS) return (NULL);

    if (flags & FNM_CASEFOLD) c = tolower((unsigned char)c);

    if (*pattern == '-' && (c2 = *(pattern+1)) != EOS && c2 != ']') {
      pattern += 2;
      if (c2 == '\\' && !(flags & FNM_NOESCAPE)) c2 = *pattern++;
      if (c2 == EOS) return (NULL);

      if (flags & FNM_CASEFOLD) c2 = tolower((unsigned char)c2);

      if ((unsigned char)c <= (unsigned char)test &&
          (unsigned char)test <= (unsigned char)c2) ok = 1;
    }
    else if (c == test) ok = 1;
  }
  return (ok == negate ? NULL : pattern);
}

//--------------------------------------------------------------------
static int fnmatch(const char *pattern, const char *string, int flags)
{
  const char *stringstart;
  char c, test;

  for (stringstart = string;;)
    switch (c = *pattern++) {
    case EOS:
      if ((flags & FNM_LEADING_DIR) && *string == '/') return (0);
      return (*string == EOS ? 0 : FNM_NOMATCH);
    case '?':
      if (*string == EOS) return (FNM_NOMATCH);
      if (*string == '/' && (flags & FNM_PATHNAME)) return (FNM_NOMATCH);
      if (*string == '.' && (flags & FNM_PERIOD) &&
          (string == stringstart ||
          ((flags & FNM_PATHNAME) && *(string - 1) == '/')))
              return (FNM_NOMATCH);
      ++string;
      break;
    case '*':
      c = *pattern;
      // Collapse multiple stars.
      while (c == '*') c = *++pattern;

      if (*string == '.' && (flags & FNM_PERIOD) &&
          (string == stringstart ||
          ((flags & FNM_PATHNAME) && *(string - 1) == '/')))
              return (FNM_NOMATCH);

      // Optimize for pattern with * at end or before /.
      if (c == EOS)
        if (flags & FNM_PATHNAME)
          return ((flags & FNM_LEADING_DIR) ||
                    strchr(string, '/') == NULL ?
                    0 : FNM_NOMATCH);
        else return (0);
      else if ((c == '/') && (flags & FNM_PATHNAME)) {
        if ((string = strchr(string, '/')) == NULL) return (FNM_NOMATCH);
        break;
      }

      // General case, use recursion.
      while ((test = *string) != EOS) {
        if (!fnmatch(pattern, string, flags & ~FNM_PERIOD)) return (0);
        if ((test == '/') && (flags & FNM_PATHNAME)) break;
        ++string;
      }
      return (FNM_NOMATCH);
    case '[':
      if (*string == EOS) return (FNM_NOMATCH);
      if ((*string == '/') && (flags & FNM_PATHNAME)) return (FNM_NOMATCH);
      if ((pattern = rangematch(pattern, *string, flags)) == NULL) return (FNM_NOMATCH);
      ++string;
      break;
    case '\\':
      if (!(flags & FNM_NOESCAPE)) {
        if ((c = *pattern++) == EOS) {
          c = '\\';
          --pattern;
        }
      }
      break;
      // FALLTHROUGH
    default:
      if (c == *string) {
      }
      else if ((flags & FNM_CASEFOLD) && (tolower((unsigned char)c) == tolower((unsigned char)*string))) {
      }
      else if ((flags & FNM_PREFIX_DIRS) && *string == EOS && ((c == '/' && string != stringstart) ||
    		  (string == stringstart+1 && *stringstart == '/')))
              return (0);
      else return (FNM_NOMATCH);
      string++;
      break;
    }
  // NOTREACHED
  return 0;
}

    static char size[15];
    static char tpath[255];
    static char path[255];	
    static char tbuffer[80];

esp_err_t get_disk_dir(char *param,esp_err_t (*print)(char *)){
    DIR *dir = NULL;
    struct dirent *ent;
    char type;
	char *buffer;
    struct stat sb;
    struct tm *tm_info;
    int statok;
	char *match;
	uint64_t total = 0;
    int nfiles = 0;

	if (Storage_active()==false) return print((char *)no_sdcard);
	buffer = GET_MEM(512U);
	if (buffer==NULL) {
		return print((char *)str_err);
	}	

	strcpy(path,get_basepath());
	strcat(path,directory);	
	if (param!=NULL) strcat(path,param);
	match = strtok(NULL, " ");

//	xSemaphoreTake(xSem_Log, portMAX_DELAY);
//	strcat(buffer,"/");		
	dir = opendir(path);
	if (dir!=NULL) {
		sprintf(buffer,"\nList of Directory [%s]\n\r",path);
		strcat(buffer,"-----------------------------------\n\r");
		print(buffer);		
		strcpy(buffer,"T  Size      Date/Time         Name\n\r");
		strcat(buffer,"-----------------------------------\n\r");
		print(buffer);			
		while ((ent = readdir(dir)) != NULL) {
			sprintf(tpath, path);
			if (path[strlen(path)-1] != '/') strcat(tpath,"/");
			strcat(tpath,ent->d_name);
			tbuffer[0] = '\0';

			if ((match == NULL) || (fnmatch(match, tpath, (FNM_PERIOD)) == 0)) {
				// Get file stat
				statok = stat(tpath, &sb);

				if (statok == 0) {
					tm_info = localtime(&sb.st_mtime);
					utc_to_tz(tm_info);					
					strftime(tbuffer, 80, "%d/%m/%Y %R", tm_info);
				}
				else sprintf(tbuffer, "                ");

				if (ent->d_type == DT_REG) {
					type = 'f';
					nfiles++;
					if (statok) strcpy(size, "       ?");
					else {
						total += sb.st_size;
						if (sb.st_size < (1024*1024)) sprintf(size,"%8d", (int)sb.st_size);
						else if ((sb.st_size/1024) < (1024*1024)) sprintf(size,"%6dKB", (int)(sb.st_size / 1024));
						else sprintf(size,"%6dMB", (int)(sb.st_size / (1024 * 1024)));
					}
				}
				else {
					type = 'd';
					strcpy(size, "       -");
				}
				strcpy(tpath,ent->d_name);
				str_lower(tpath);
				sprintf(buffer,"%c  %s  %s  %s\n\r",
					type,
					size,
					tbuffer,
					tpath
				);
				print(buffer);
			}
		}			
	} else {
		sprintf(buffer,"Directory %s not found\n\r",path);
		print(buffer);
	}

    if (total) {
        print("-----------------------------------\n\r");
    	if (total < (1024*1024)) sprintf(buffer,"   %8d", (int)total);
    	else if ((total/1024) < (1024*1024)) sprintf(buffer,"   %6dKB", (int)(total / 1024));
    	else sprintf(buffer,"   %6dMB", (int)(total / (1024 * 1024)));
    	sprintf(tpath," in %d file(s)\n\r", nfiles);
		strcat(buffer,tpath);
		print(buffer);
		print("-----------------------------------\n\r");
		closedir(dir);

		if (SPIFFS_partition()) {
			unsigned int tot=0, used=0;
			esp_spiffs_info(NULL, &tot, &used);
			sprintf(buffer,"SPIFFS: free %d KB of %d KB\n\r", (tot-used) / 1024, tot / 1024);
			strcat(buffer,"-----------------------------------\n\r");
			print(buffer);
		} else {
			strcpy(buffer,get_sizefat());
			strcat(buffer,"-----------------------------------\n\r");
			print(buffer);			
		}	
    }

	free(buffer);
	return ESP_OK;
}

esp_err_t add_cmd(char *cmd, char *help_msg, esp_err_t (*action)(char *,esp_err_t (*f)(char *))) {
	cmd_node_t *node,*search;

	node = GET_MEM(sizeof(cmd_node_t));
	if (node == NULL) {
        ESP_LOGE(TAG, "%s",str_err);
		return ESP_FAIL;
	}
	node->cmd = cmd;
	node->msg_help = help_msg;
	node->action = action;
	node->next = NULL;

	if (lista==NULL) lista=node;
	else {
		search = lista;
		while (search->next!=NULL) search=search->next;
		search->next=node;
	}

	return ESP_OK;
}

esp_err_t date(char *param,esp_err_t (*print)(char *)){
	char *buffer;
	time_t now;
	struct tm timeinfo;
	int min,hour,mday,mon,year;
	char *strftime_buf;

    strftime_buf = (char *) GET_MEM(SIZE_STR_TIME);
    if (!strftime_buf) {
        return print((char *)str_err);
    }		

	buffer = GET_MEM(512U);
	if (buffer==NULL) {
		free(strftime_buf);
		return print((char *)str_err);
	}	

	time(&now);	
	localtime_r(&now, &timeinfo);
	utc_to_tz(&timeinfo);
	strftime(strftime_buf, SIZE_STR_TIME, "%c", &timeinfo);
	sprintf(buffer,"The act date/time is: %s.\n\r",strftime_buf);
	print(buffer);
	if (param) {
		if(sscanf(param,"%d-%d-%d-%d:%d",&year,&mon,&mday,&hour,&min) != EOF) {
			/* convert to unix time structure */
			timeinfo.tm_sec = 0;
			timeinfo.tm_min = min;
			timeinfo.tm_hour = hour;
			timeinfo.tm_mday = mday;
			timeinfo.tm_mon  = mon - 1;
			timeinfo.tm_year = year - 1900;
			timeinfo.tm_isdst = 1;

			tz_to_utc(&timeinfo);
			const struct timeval tv = {mktime(&timeinfo), 0};
			settimeofday(&tv,NULL);

			time(&now);	
			localtime_r(&now, &timeinfo);
			utc_to_tz(&timeinfo);
			strftime(strftime_buf, SIZE_STR_TIME, "%c", &timeinfo);
			sprintf(buffer,"The new date/time is: %s.",strftime_buf);
			print(buffer);

			now_to_rtc();
		}		
	}
	free(buffer);	
	free(strftime_buf);
	return ESP_OK;
}

esp_err_t update_ntp(char *param,esp_err_t (*print)(char *)){
	char *buffer;
	time_t now;
	struct tm timeinfo;
	char *strftime_buf;

    strftime_buf = (char *) GET_MEM(SIZE_STR_TIME);
    if (!strftime_buf) {
        return print((char *)str_err);
    }		

	buffer = GET_MEM(512U);
	if (buffer==NULL) {
		free(strftime_buf);
		return print((char *)str_err);
	}	

	time(&now);	
	localtime_r(&now, &timeinfo);
	utc_to_tz(&timeinfo);
	strftime(strftime_buf, SIZE_STR_TIME, "%c", &timeinfo);
	sprintf(buffer,"The act date/time is: %s.\n\r",strftime_buf);
	print(buffer);

	esp_err_t ret = ntp_update();
	if (ret == ESP_OK) {
	sprintf(buffer,"Date updated by Internet successfully.\n\r");
	print(buffer);
	}
	free(buffer);
	free(strftime_buf);
	return ESP_OK;
}

esp_err_t format_spiffs(char *param,esp_err_t (*print)(char *)){
	esp_err_t ret;

	print("Formating SPIFFS Filesystem. Please wait...\r\n");
	ret=logger_format_spiffs();
	if (ret==ESP_OK) print("Format of SPIFFS Filesystem success.\r\n");
	else print("Error with format of SPIFFS Filesystem.\r\n");
	return ESP_OK;
}	

char *prompt(void) {
	return (char *) &directory;
}

esp_err_t change_directory(char *param,esp_err_t (*print)(char *)){
	char *path;
	DIR *dp;	

	if (!param) {
		print("Error, not parameter given.\r\n");
		return ESP_OK;
	}
    path = (char *) GET_MEM(256);
    if (!path) {
        return print((char *)str_err);
    }	
	strcpy(path,param);
	if (path[0]=='/') {
		// Absolute path
		strcpy(directory,path);
	} else {
		// Relative path
		if ((path[0]=='.') && (path[1]=='.')) {
			
			if (directory[1] == 0) print("Cannot change, in root directory.\r\n");
			else {
				char *ptr = strrchr(directory,'/');
				if (ptr == &(directory[0])) directory[1]=0;
				else *ptr=0;
			}
		} else {
			strcpy(path,get_basepath());
			strcat(path,directory);
			strcat(path,param);
			if ((dp = opendir(path))!=NULL) {
				strcpy(path,directory);
				strcat(path,param);				
				strcpy(directory,path);
				(void) closedir (dp);
			}
			else {
				sprintf(path,"Cannot change, directory %s not found.\r\n",param);
				print(path);
			}
		}
	}
	free(path);
	return ESP_OK;
}	


esp_err_t command(char *ibuf,esp_err_t (*c_print)(char *), bool *end) {
	char *comando, *param;
	esp_err_t ret=ESP_OK;
	cmd_node_t *node;
    *end=0;
	bool noparam=false;
	char *buffer;

	buffer = GET_MEM(500U);
	if (buffer==NULL) {
        ESP_LOGE(TAG, "%s",str_err);
		return ESP_FAIL;		
	}
	int i=0;
	while ((i<strlen(ibuf)) && (*(ibuf+i)!=' ')) i++;
	if (i<strlen(ibuf))	strcpy(buffer,ibuf+i+1);
	else noparam=true;

	comando = strtok(ibuf, " ");
	if (comando == NULL) {	
		free(buffer);
		return ESP_OK;		
	}
	param = strtok(NULL, " ");
	ESP_LOGD(TAG,"Entrando command: %s.",ibuf);
	if (strcmp(comando, "exit") == 0) {
		*end= 1;
		c_print((char *)msg_exit);
	} else if (strcmp(comando, "help") == 0) {
		// Traverse linked list and put help
		c_print((char *)msg_help);
		node=lista;
		while(node!=NULL) {
			sprintf(buffer,"  %s : %s.\n\r",node->cmd,node->msg_help);
			c_print(buffer);
			node=node->next;
		}
	} else if (strcmp(comando, "st") == 0) {
		uint32_t times;
		if (param!=NULL) times = atoi(param);
		else times=500;
		ret = print_real_time_stats(times,c_print);
	} else if (strcmp(comando, "format") == 0) {
		ret = format_spiffs(param,c_print);					
	} else if (strcmp(comando, "cat") == 0) {
		ret = cat_ascii(param,c_print);
	} else if (strcmp(comando, "hd") == 0) {
		ret = dump_hex(param,c_print);	
	} else if (strcmp(comando, "rm") == 0) {
		ret = del_disk_file(param,c_print);		
	} else if (strcmp(comando, "date") == 0) {
		ret = date(param,c_print);
	} else if (strcmp(comando, "ntp") == 0) {
		ret = update_ntp(param,c_print);
	} else if (strcmp(comando, "ls") == 0) {
		ret = get_disk_dir(param,c_print);
	} else if (strcmp(comando, "cd") == 0) {
		ret = change_directory(param,c_print);		
	} else if (strcmp(comando, "pwd") == 0) {
		sprintf(buffer,"Actual Directory is: %s.\n\r",directory);
		c_print(buffer);
		ret=ESP_OK;	
	} else 	{
		// Traverse linked list and put help
		node=lista;
		while (node!=NULL) {
			ESP_LOGD(TAG,"Analizando comando: %s.",node->cmd);
			if (strcmp(comando, node->cmd) == 0) {
				ESP_LOGD(TAG,"Encontrado comando: %s, Ejecutando.",node->cmd);
				if (noparam) ret = node->action(NULL,c_print);
				else ret = node->action(buffer,c_print);
				if (ret!=ESP_OK) {
					ESP_LOGE(TAG, "Error %0X(%s) ejecutando comando: %s",ret,esp_err_to_name(ret),node->cmd);
					free(buffer);
					return ESP_OK;
				}
				free(buffer);
				return ESP_OK;
			}
			node=node->next;
		}
		c_print((char *)no_cmd);
		c_print(comando);
	}
	if (ret!=ESP_OK) {
		ESP_LOGE(TAG, "Error %0X(%s) ejecutando comando.",ret,esp_err_to_name(ret));
		free(buffer);
		return ESP_OK;
	}	
	free(buffer);
	return ESP_OK;	
}		

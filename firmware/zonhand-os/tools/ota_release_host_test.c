/* SPDX-License-Identifier: Apache-2.0
 * Release bounds, GitHub Releases URL checks, and SemVer comparison. */
#include "ota_online.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static const char *valid = "{\"schema\":1,\"version\":\"0.0.10\",\"project\":\"" PICO_OTA_PROJECT "\",\"board\":\"" PICO_OTA_BOARD "\",\"layout\":\"" PICO_OTA_LAYOUT "\",\"minimum_base_version\":\"0.0.1\",\"url\":\"https://github.com/magicxlll/zOnhand/releases/download/v0.0.10/zOnhand_metalio47_firmware.bin\",\"sha256\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\",\"notes\":\"Test release\",\"size\":4096}";
int main(void) {
 pico_release_t release;
 assert(pico_release_parse(valid,strlen(valid),&release)==ESP_OK);
 assert(release.size==4096 && !strcmp(release.version,"0.0.10"));
 assert(pico_version_compare("0.0.10","0.0.9")>0);
 assert(pico_version_compare("0.0.11","0.0.10")>0);
 assert(pico_version_compare("0.3.3-rc79","0.3.3-rc9")>0);
 assert(pico_version_compare("0.3.3","0.3.3-rc79")>0);
 assert(pico_version_compare("0.4.0-rc1","0.3.3")>0);
 assert(pico_version_compare("0.0.10-zn","0.0.10")>0);
 assert(pico_version_compare("0.0.10-zn.1","0.0.10-zn")>0);
 assert(pico_release_url_valid("https://github.com/magicxlll/zOnhand/releases/download/v0.0.10/zOnhand_metalio47_firmware.bin"));
 assert(pico_release_url_valid("https://raw.githubusercontent.com/magicxlll/zOnhand/main/ota/zOnhand_metalio47_firmware.bin"));
 assert(pico_release_url_valid("https://cdn.jsdelivr.net/gh/magicxlll/zOnhand@main/ota/zOnhand_metalio47_firmware.bin"));
 assert(!pico_release_url_valid("https://github.com/magicxlll/zOnhand/releases/download/v0.0.10/sub/fw.bin"));
 assert(!pico_release_url_valid("https://github.com/magicxlll/zOnhand/releases/download/v0.0.10/../fw.bin"));
 assert(!pico_release_url_valid("https://github.com/magicxlll/zOnhand/releases/download/v0.0.10/.bin"));
 assert(!pico_release_url_valid("https://github.com/other/zOnhand/releases/download/v0.0.10/fw.bin"));
 assert(!pico_release_url_valid("https://github.com.evil/magicxlll/zOnhand/releases/download/v0.0.10/fw.bin"));
 assert(!pico_release_url_valid("https://github.com/magicxlll/zOnhand/releases/download/v0.0.10/fw.bin?url=evil"));
 assert(!pico_release_url_valid("http://github.com/magicxlll/zOnhand/releases/download/v0.0.10/fw.bin"));
 assert(!pico_release_url_valid("https://raw.githubusercontent.com/magicxlll/zOnhand/main/ota/../a.bin"));
 assert(pico_release_parse(valid,strlen(valid)+1,&release)!=ESP_OK);
 assert(pico_release_parse("{}",2,&release)!=ESP_OK);
 char altered[2048]; snprintf(altered,sizeof(altered),"%s junk",valid);
 assert(pico_release_parse(altered,strlen(altered),&release)!=ESP_OK);
 snprintf(altered,sizeof(altered),"{\"schema\":1,%s",valid+1);
 assert(pico_release_parse(altered,strlen(altered),&release)!=ESP_OK);
 strcpy(altered,valid); char *p=strstr(altered,"4096"); memcpy(p,"1e10",4);
 assert(pico_release_parse(altered,strlen(altered),&release)!=ESP_OK);
 strcpy(altered,valid); p=strstr(altered,PICO_OTA_BOARD); p[0]='X';
 assert(pico_release_parse(altered,strlen(altered),&release)!=ESP_OK);
 strcpy(altered,valid); p=strstr(altered,"0123456789abcdef"); p[0]='z';
 assert(pico_release_parse(altered,strlen(altered),&release)!=ESP_OK);
 snprintf(altered,sizeof(altered),"%s",valid); p=strstr(altered,PICO_OTA_PROJECT);p[0]='X';
 assert(pico_release_parse(altered,strlen(altered),&release)!=ESP_OK);
 const unsigned sizes[]={0x400001,0x500000,0x500001};
 for(unsigned i=0;i<3;++i){p=strstr(valid,"4096");size_t prefix=p-valid;
  snprintf(altered,sizeof(altered),"%.*s%u%s",(int)prefix,valid,sizes[i],p+4);
  assert((pico_release_parse(altered,strlen(altered),&release)==ESP_OK)==(sizes[i]<=PICO_OTA_IMAGE_MAX));
 }
 puts("PASS: release schema, bounded size, hashes, version ordering, board, duplicate/trailing payload and HTTPS GitHub origin");
}

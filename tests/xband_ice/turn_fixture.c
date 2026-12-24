#include "juice/juice.h"
#include "platform/rnet_platform.h"
#include <stdio.h>
int main(int argc,char **argv) {
    if(argc!=2)return 2;
    rnet_os_startup();
    juice_server_credentials_t credential={"xband-loopback","local-test-only",0};
    juice_server_config_t config={0};config.bind_address="127.0.0.1";config.external_address="127.0.0.1";
    config.credentials=&credential;config.credentials_count=1;config.max_allocations=8;config.realm="XBAND loopback fixture";
    juice_server_t *server=juice_server_create(&config);if(!server)return 3;
    FILE *file=fopen(argv[1],"w");if(!file){juice_server_destroy(server);return 4;}
    fprintf(file,"%u\n",juice_server_get_port(server));fclose(file);
    for(unsigned i=0;i<1800;i++)rnet_os_sleep_micros(100000);
    juice_server_destroy(server);return 0;
}

#include <nvs_flash.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <Preferences.h>
#include <mbedtls/md.h>

constexpr int PORT = 32137;
Preferences prefs;
WiFiUDP udp;
WiFiServer server(PORT);
WiFiClient peer;
String deviceId, secret, challenge, request, pending;
uint32_t connectedAt;
bool online;

String randomHex() {
    char buf[33];
    for (int i=0;i<32;i+=8) snprintf(buf+i,9,"%08lx",(unsigned long)esp_random());
    return String(buf);
}

String signMessage(String msg) {
    unsigned char digest[32];
    char result[65];
    if (mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),
        (const unsigned char*)secret.c_str(),secret.length(),
        (const unsigned char*)msg.c_str(),msg.length(),digest)) return "FAIL";
    for(int i=0;i<32;i++) snprintf(result+2*i,3,"%02x",digest[i]);
    return String(result);
}

void initNetwork() {
    char id[16];
    snprintf(id,sizeof(id),"%012llx",ESP.getEfuseMac());
    deviceId=id;
    esp_err_t status=nvs_flash_init();
    if(status!=ESP_OK || !prefs.begin("brctrl",false)) {
        Serial.printf("NVS %s\n",esp_err_to_name(status));
        return;
    }
    secret=prefs.getString("adminKey","admin");
    WiFi.persistent(false);
    if (prefs.getString("ssid","").length()) {
        WiFi.setAutoReconnect(true);
        WiFi.begin(prefs.getString("ssid","").c_str(),prefs.getString("pass","").c_str());
    }
}

String unhex(String value) {
    String out;
    if(value.length()%2) return "";
    for(unsigned i=0;i<value.length();i+=2) {
        if(!isxdigit(value[i]) || !isxdigit(value[i+1])) return "";
        out+=char(strtol(value.substring(i,i+2).c_str(),nullptr,16));
    }
    return out;
}

void configure(String line) {
    if(phase!=Idle) { Serial.println("BUSY"); return; }
    int sep=line.indexOf(' ',5);
    String ssid=unhex(line.substring(5,sep)), pass=unhex(line.substring(sep+1));
    if(sep<0 || !ssid.length() || ssid.length()>32 || pass.length()<8 || pass.length()>63) {
        Serial.printf("ERR %d\n",__LINE__); return;
    }

    nvs_handle_t handle;
    esp_err_t err=nvs_open("brctrl",NVS_READWRITE,&handle);
    if(err==ESP_OK) {
        err=nvs_set_str(handle,"ssid",ssid.c_str());
        if(!err) err=nvs_set_str(handle,"pass",pass.c_str());

        if(!err) err=nvs_commit(handle);
        nvs_close(handle);
    }
    if(err) {Serial.printf("ERR %s\n",esp_err_to_name(err)); return;}
    Serial.println("PAIR "+deviceId+" "+secret);
    Serial.flush();
    ESP.restart();
}

void replyToPeer(String result) {
    String body=challenge+" "+result;
    peer.println(result+" "+signMessage(body));
}

void networkLoop() {
    if(!WiFi.isConnected()) {
        if(online) { peer.stop(); udp.stop(); server.end(); online=false; pending=""; }
        return;
    }
    if(!online) {
        server.begin();
        udp.begin(PORT);
        online=true;
        Serial.println("IP "+WiFi.localIP().toString());
    }
    if(udp.parsePacket()) {
        char buf[32]={};
        int n=udp.read(buf,31);
        if(n==9 && !memcmp(buf,"BRCTRL/2?",9)) {
            udp.beginPacket(udp.remoteIP(),udp.remotePort());
            udp.print("BRCTRL/2 "+deviceId+" "+ESP.getChipModel());
            udp.endPacket();
        }
    }
    if(!peer.connected()) {
        peer.stop();
        peer=server.accept();
        if(!peer) return;
        pending=""; request="";
        connectedAt=millis();
        challenge=deviceId+" "+randomHex();
        peer.println(challenge+" "+signMessage(challenge));
    }
    if(pending.length()) {
        if(phase==Idle) {
            replyToPeer("DONE "+pending);
            pending="";
            peer.stop();
        }
        return;
    }
    if(millis()-connectedAt>2500) { peer.stop(); return; }
    while(peer.available()) {
        int c=peer.read();
        if(c=='\n') {
            int sep=request.indexOf(' ');
            String cmd=request.substring(0,sep);
            if(sep<0 || request.length()!=unsigned(sep+65) || !secret.length() ||
               request.substring(sep+1)!=signMessage(challenge+" "+cmd)) {
                peer.stop(); return;
            }
            if(cmd=="STATUS") replyToPeer(phase==Idle?"IDLE":"BUSY");
            else if(cmd!="ENTER" && cmd!="RESET") replyToPeer("ERR");
            else if(phase!=Idle) replyToPeer("BUSY");
            else {
                pending=cmd;
                startCycle(cmd=="ENTER");
                replyToPeer("ACK "+cmd);
                return;
            }
            peer.stop(); return;
        }
        if(c<32 || c>126 || request.length()>80) { peer.stop(); return; }
        request+=char(c);
    }
}


void serialKey(const char* line) {
    if (line[3]) {
        if (phase != Idle) { Serial.println("BUSY"); return; }
        String next(line+4);
        if (!next.length() || next.length()>64 || next.indexOf(' ')>=0 ||
            prefs.putString("adminKey",next)!=next.length()) {
            Serial.println("ERR"); return;
        }
        peer.stop();
        secret=next;
    }
    Serial.println("KEY "+deviceId+" "+secret);
}

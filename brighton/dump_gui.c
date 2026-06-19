#include <stdio.h>
#include <string.h>
#include "brighton.h"

extern brightonApp miniApp;
extern brightonApp prophetApp;
extern brightonApp hammondApp;
extern brightonApp junoApp;
extern brightonApp dxApp;
extern brightonApp explorerApp;
extern brightonApp mixApp;
extern brightonApp hammondB3App;
extern brightonApp voxApp;
extern brightonApp rhodesApp;
extern brightonApp rhodesBassApp;
extern brightonApp pro10App;
extern brightonApp prophet52App;
extern brightonApp obxApp;
extern brightonApp obxaApp;
extern brightonApp polyApp;
extern brightonApp poly6App;
extern brightonApp axxeApp;
extern brightonApp odysseyApp;
extern brightonApp memMoogApp;
extern brightonApp arp2600App;
extern brightonApp sAksApp;
extern brightonApp ms20App;
extern brightonApp solinaApp;
extern brightonApp roadrunnerApp;
extern brightonApp granularApp;
extern brightonApp realisticApp;
extern brightonApp voxM2App;
extern brightonApp jupiterApp;
extern brightonApp bitoneApp;
extern brightonApp bit99App;
extern brightonApp bit100App;
extern brightonApp masterApp;
extern brightonApp cs80App;
extern brightonApp pro1App;
extern brightonApp voyagerApp;
extern brightonApp sonic6App;
extern brightonApp trilogyApp;
extern brightonApp stratusApp;
extern brightonApp poly800App;
extern brightonApp bme700App;
extern brightonApp bmApp;
extern brightonApp sidApp;
extern brightonApp sid2App;

brightonApp *apps[] = {
    &miniApp, &prophetApp, &hammondApp, &junoApp, &dxApp, &explorerApp,
    &mixApp, &hammondB3App, &voxApp, &rhodesApp, &rhodesBassApp, &pro10App,
    &prophet52App, &obxApp, &obxaApp, &polyApp, &poly6App, &axxeApp,
    &odysseyApp, &memMoogApp, &arp2600App, &sAksApp, &ms20App, &solinaApp,
    &roadrunnerApp, &granularApp, &realisticApp, &voxM2App, &jupiterApp,
    &bitoneApp, &bit99App, &bit100App, &masterApp, &cs80App, &pro1App,
    &voyagerApp, &sonic6App, &trilogyApp, &stratusApp, &poly800App,
    &bme700App, &bmApp, &sidApp, &sid2App
};

int main() {
    printf("[\n");
    int num_apps = sizeof(apps) / sizeof(apps[0]);
    for(int i = 0; i < num_apps; i++) {
        brightonApp *app = apps[i];
        if (!app) continue;
        printf("  {\n");
        printf("    \"name\": \"%s\",\n", app->name ? app->name : "");
        printf("    \"width\": %d,\n", app->width);
        printf("    \"height\": %d,\n", app->height);
        printf("    \"resources\": [\n");
        for (int r = 0; r < app->nresources; r++) {
            brightonResource *res = &app->resources[r];
            printf("      {\n");
            printf("        \"name\": \"%s\",\n", res->name ? res->name : "");
            printf("        \"x\": %d, \"y\": %d, \"width\": %d, \"height\": %d,\n", res->x, res->y, res->width, res->height);
            printf("        \"image\": \"%s\",\n", res->image ? res->image : "");
            printf("        \"devices\": [\n");
            for (int d = 0; d < res->ndevices; d++) {
                brightonLocations *loc = &res->devlocn[d];
                printf("          { \"name\": \"%s\", \"type\": %d, \"x\": %f, \"y\": %f, \"w\": %f, \"h\": %f, \"min\": %f, \"max\": %f, \"def\": %d, \"image\": \"%s\", \"flags\": %u }",
                    loc->name ? loc->name : "", loc->device, loc->x, loc->y, loc->width, loc->height, loc->from, loc->to, loc->val, loc->image ? loc->image : "", loc->flags);
                if (d < res->ndevices - 1) printf(",\n");
                else printf("\n");
            }
            printf("        ]\n");
            printf("      }%s\n", (r < app->nresources - 1) ? "," : "");
        }
        printf("    ]\n");
        printf("  }%s\n", (i < num_apps - 1) ? "," : "");
    }
    printf("]\n");
    return 0;
}

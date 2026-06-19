#include <stdio.h>
#include "brighton.h"
extern brightonApp miniApp;
int main() {
    printf("MiniApp name: %s\n", miniApp.name);
    return 0;
}

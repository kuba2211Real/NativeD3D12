#include <xf86drm.h>
#include <array>
#include <iostream>
int main(){ std::array<drmDevicePtr,64> ds{}; int n=drmGetDevices2(0,ds.data(),64); std::cout<<n<<"\n"; for(int i=0;i<n;i++) std::cout<<ds[i]->nodes[DRM_NODE_RENDER]<<" "<<ds[i]->bustype<<"\n"; if(n>0) drmFreeDevices(ds.data(),n); }

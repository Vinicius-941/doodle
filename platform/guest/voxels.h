#pragma once
// Included inside namespace console. Cache one compact record per exposed voxel.
// Layout (z*width + x)*height + y. A changed block invalidates five columns.
static const Array& voxelArray(const Value& v) {
    const auto& p=std::get<shared_ptr<Array>>(v);
    if(!p) throw runtime_error("invalid voxel array");
    return *p;
}
static int voxelInt(const Value& v,int lo,int hi) {
    double d=std::get<double>(v);
    if(!(d>=lo && d<=hi && d==floor(d)))throw runtime_error("invalid voxel index");
    return int(d);
}
static Value voxelColumn(Instance&,Args& a) {
    const auto& blocks=voxelArray(a.at(0));
    int w=voxelInt(a.at(1),1,1024), h=voxelInt(a.at(2),1,4096);
    int x=voxelInt(a.at(3),0,w-1), z=voxelInt(a.at(4),0,w-1);
    if(uint64_t(w)*w*h!=blocks.size())throw runtime_error("voxel dimensions");
    auto out=make_shared<Array>();
    for(int y=0;y<h;y++){
        size_t i=(size_t(z)*w+x)*h+y;
        int kind=voxelInt(blocks[i],0,255);
        if(!kind)continue;
        int faces=(x==0 || !std::get<double>(blocks[i-h])) |
                  ((x==w-1 || !std::get<double>(blocks[i+h]))<<1) |
                  ((y==0 || !std::get<double>(blocks[i-1]))<<2) |
                  ((y==h-1 || !std::get<double>(blocks[i+1]))<<3) |
                  ((z==0 || !std::get<double>(blocks[i-w*h]))<<4) |
                  ((z==w-1 || !std::get<double>(blocks[i+w*h]))<<5);
        if(faces)out->emplace_back(double((y<<14)|(kind<<6)|faces));
    }
    return Value(out);
}
static Value drawVoxels(Instance&,Args& a) {
    const auto& columns=voxelArray(a.at(0));
    int w=voxelInt(a.at(1),1,1024);
    if(columns.size()!=size_t(w)*w)throw runtime_error("voxel columns");
    const auto& materials=voxelArray(a.at(2));
    Vec3 eye=argVec(a,3), f=argVec(a,4);
    double fov=argNum(a,5);
    int r=voxelInt(a.at(6),1,1024);
    if(!(fov>0 && fov<180 && f.dot(f)>0 && isfinite(f.dot(f))))throw runtime_error("voxel camera");
    f=f*(1/sqrt(f.dot(f)));
    double flat=sqrt(f.x*f.x+f.z*f.z);
    Vec3 side=flat>1e-8?Vec3{f.z/flat,0,-f.x/flat}:Vec3{1,0,0};
    Vec3 up{-f.y*side.z, f.x*side.z-f.z*side.x, f.y*side.x};
    double ty=tan(fov*3.141592653589793/360.), tx=ty*16/9;
    // Bounding sphere of a unit cube against the four unnormalized side planes.
    double px=sqrt(.75*(1+tx*tx)), py=sqrt(.75*(1+ty*ty));
    int count=0;
    for(int z=0;z<w;z++){
        double dz=z+.5-eye.z;
        if(abs(dz)>=r)continue;
        for(int x=0;x<w;x++){
            double dx=x+.5-eye.x;
            if(dx*dx+dz*dz>=r*r)continue;
            for(const auto& cell:voxelArray(columns[z*w+x])){
                int code=voxelInt(cell,0,(1<<26)-1);
                int y=code>>14;
                double dy=y+.5-eye.y;
                // Only an exposed face toward the camera can contribute pixels.
                if(!((dx>.5 && (code&1)) || (dx<-.5 && (code&2)) ||
                     (dy>.5 && (code&4)) || (dy<-.5 && (code&8)) ||
                     (dz>.5 && (code&16)) || (dz<-.5 && (code&32))))continue;
                Vec3 delta{dx,dy,dz};
                double depth=delta.dot(f);
                if(depth<-.867 || abs(delta.dot(side))>depth*tx+px || abs(delta.dot(up))>depth*ty+py)continue;
                const auto& mat=std::get<string>(materials.at((code>>6)&255));
                bool obj=mat.size()>4 && mat.compare(mat.size()-4,4,".obj")==0;
                screen->put(Draw{ThreeD});screen->s("draw_mesh");screen->u(obj?5:6);
                if(obj)screen->val(mat);else screen->val(0.);
                screen->val(Vec3{x+.5,y+.5,z+.5});screen->val(Vec3{});
                screen->val(1.);screen->val(double(0xffffff));
                if(!obj)screen->val(mat);
                ++count;
            }
        }
    }
    return Value(double(count));
}

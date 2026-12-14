#include "linux_render3d.h"

#include "../sdk/obj.h"

#include <GL/gl.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <map>
#include <stdexcept>
#include <utility>

namespace doodle::linux_gl {
namespace fs = std::filesystem;

struct Vec3d { double x = 0, y = 0, z = 0; };
static Vec3d operator+(Vec3d a, Vec3d b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
static Vec3d operator-(Vec3d a, Vec3d b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
static Vec3d operator*(Vec3d a, double s) { return {a.x*s,a.y*s,a.z*s}; }
static double dot(Vec3d a, Vec3d b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
static Vec3d cross(Vec3d a, Vec3d b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
static Vec3d normalized(Vec3d a) { const double n=std::sqrt(dot(a,a)); return n>1e-12?a*(1/n):Vec3d{}; }
static Vec3d fromValue(const Value& v, const char* name) {
    const auto* p=std::get_if<Vec3>(&v);
    if(!p) throw std::runtime_error(std::string(name)+" precisa ser Vec3");
    return {p->x,p->y,p->z};
}
static double number(const std::vector<Value>& a,std::size_t i,const char* name,double fallback) {
    if(i>=a.size()) return fallback;
    const auto* p=std::get_if<double>(&a[i]);
    if(!p) throw std::runtime_error(std::string(name)+" recebeu argumento numérico inválido");
    return *p;
}
static Vec3d vectorArg(const std::vector<Value>& a,std::size_t i,const char* name) {
    if(i>=a.size()) throw std::runtime_error(std::string(name)+" recebeu argumento ausente");
    return fromValue(a[i],name);
}
static std::string stringArg(const std::vector<Value>& a,std::size_t i,const char* name) {
    if(i>=a.size()||!std::holds_alternative<std::string>(a[i])) throw std::runtime_error(std::string(name)+" espera texto");
    return std::get<std::string>(a[i]);
}
static Vec3d color(std::uint32_t rgb,double intensity=1) {
    return {((rgb>>16)&255)/255.0*intensity,((rgb>>8)&255)/255.0*intensity,(rgb&255)/255.0*intensity};
}

struct Light { int type=0; Vec3d pos{},dir{},rgb{}; double range=0,angle=45; };
struct Camera { Vec3d pos{0,3,8},target{}; double fov=60,orthoWidth=0; };
struct ModelPart { std::vector<ObjVertex> vertices; Vec3d rgb{1,1,1}; unsigned texture=0; };
struct Model { std::vector<ModelPart> parts; };

struct Render3D::Impl {
    doodle::platform::Resources* resources=nullptr;
    ProgramContextProvider context;
    TextureProvider texture;
    Camera camera;
    Vec3d ambient{0.35,0.35,0.4};
    std::vector<Light> lights;
    double time=0;
    std::size_t calls=0;
    bool projectionReady=false;
    bool ps1=false;
    std::map<std::string,Model> models;

    Model& model(const std::string& path) {
        const std::string key=(context?context().saveNamespace():std::string())+"/"+path;
        auto found=models.find(key); if(found!=models.end()) return found->second;
        auto read=[&](const std::string& relative)->std::string {
            doodle::platform::Bytes bytes;
            if(!resources||!resources->read(relative,bytes)) throw std::runtime_error("arquivo de modelo não encontrado: "+relative);
            return std::string(bytes.begin(),bytes.end());
        };
        const fs::path modelPath=fs::u8path(path);
        std::vector<ObjPart> parsed;
        try {
            parsed=parseObj(read(path),[&](const std::string& file){ return read((modelPath.parent_path()/fs::u8path(file)).generic_string()); });
        } catch(const std::exception& e) { throw std::runtime_error(path+": "+e.what()); }
        Model result;
        for(auto& part:parsed) {
            ModelPart p; p.vertices=std::move(part.tris); p.rgb={part.color.x,part.color.y,part.color.z};
            if(!part.texture.empty()) {
                const auto texturePath=(modelPath.parent_path()/fs::u8path(part.texture)).generic_string();
                p.texture=texture?texture(texturePath):0;
            }
            result.parts.push_back(std::move(p));
        }
        return models.emplace(key,std::move(result)).first->second;
    }
    void setProjection() {
        glMatrixMode(GL_PROJECTION); glLoadIdentity();
        if(camera.orthoWidth>0) {
            const double half=camera.orthoWidth/2, halfY=half*180.0/320.0;
            glOrtho(-half,half,-halfY,halfY,-500,500);
        } else {
            const double nearPlane=.1,farPlane=500;
            const double top=nearPlane*std::tan(camera.fov*3.14159265358979323846/360.0);
            const double right=top*320.0/180.0;
            glFrustum(-right,right,-top,top,nearPlane,farPlane);
        }
        glMatrixMode(GL_MODELVIEW); glLoadIdentity();
        const Vec3d f=normalized(camera.target-camera.pos), up0{0,1,0};
        const Vec3d s=normalized(cross(f,up0)), u=cross(s,f);
        const GLfloat m[16]={GLfloat(s.x),GLfloat(u.x),GLfloat(-f.x),0,
                             GLfloat(s.y),GLfloat(u.y),GLfloat(-f.y),0,
                             GLfloat(s.z),GLfloat(u.z),GLfloat(-f.z),0,0,0,0,1};
        glLoadMatrixf(m); glTranslated(-camera.pos.x,-camera.pos.y,-camera.pos.z);
        projectionReady=true;
        applyLights();
    }
    void applyLights() {
        GLfloat amb[4]={GLfloat(ambient.x),GLfloat(ambient.y),GLfloat(ambient.z),1};
        glLightModelfv(GL_LIGHT_MODEL_AMBIENT,amb);
        std::vector<Light> active=lights;
        if(active.empty()) active.push_back({0,{}, {0.5,-1,0.7},{1,1,1},0,45});
        for(int i=0;i<8;++i) {
            const GLenum id=GL_LIGHT0+i;
            if(i>=static_cast<int>(active.size())) { glDisable(id); continue; }
            const auto& l=active[i]; glEnable(id);
            GLfloat pos[4]={GLfloat(l.pos.x),GLfloat(l.pos.y),GLfloat(l.pos.z),1};
            if(l.type==0) { pos[0]=GLfloat(-l.dir.x);pos[1]=GLfloat(-l.dir.y);pos[2]=GLfloat(-l.dir.z);pos[3]=0; }
            GLfloat diff[4]={GLfloat(l.rgb.x),GLfloat(l.rgb.y),GLfloat(l.rgb.z),1},black[4]={0,0,0,1};
            GLfloat direction[3]={GLfloat(l.dir.x),GLfloat(l.dir.y),GLfloat(l.dir.z)};
            glLightfv(id,GL_POSITION,pos); glLightfv(id,GL_DIFFUSE,diff); glLightfv(id,GL_AMBIENT,black); glLightfv(id,GL_SPECULAR,black);
            glLightfv(id,GL_SPOT_DIRECTION,direction);
            glLightf(id,GL_SPOT_CUTOFF,l.type==2?GLfloat(std::clamp(l.angle/2,1.0,90.0)):180.f);
            glLightf(id,GL_SPOT_EXPONENT,l.type==2?8.f:0.f);
            glLightf(id,GL_CONSTANT_ATTENUATION,1.f);
            glLightf(id,GL_QUADRATIC_ATTENUATION,l.type==0?0.f:GLfloat(25/std::max(.01,l.range*l.range)));
        }
    }
    void prepare() {
        if(!projectionReady) {
            glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS); glEnable(GL_LIGHTING); glEnable(GL_NORMALIZE);
            glEnable(GL_COLOR_MATERIAL); glColorMaterial(GL_FRONT_AND_BACK,GL_AMBIENT_AND_DIFFUSE);
            setProjection();
        }
    }
    void restore2D() {
        glDisable(GL_TEXTURE_2D); glDisable(GL_DEPTH_TEST); glDisable(GL_LIGHTING);
        glDisable(GL_CULL_FACE); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(1,1,1,1);
        glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0,320,180,0,-1000,1000);
        glMatrixMode(GL_MODELVIEW); glLoadIdentity();
        // A subsequent draw_mesh must rebuild the camera projection after this 2D restore.
        projectionReady=false;
    }
    static void vertex(const ObjVertex& v) {
        glNormal3d(v.normal.x,v.normal.y,v.normal.z); glTexCoord2d(v.u,v.v); glVertex3d(v.pos.x,v.pos.y,v.pos.z);
    }
    void emitPrimitive(int mesh) {
        constexpr int slices=18, stacks=10;
        if(mesh==0) { // unit cube
            const Vec3d normals[6]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
            const Vec3d faces[6][4]={{{.5,-.5,-.5},{.5,.5,-.5},{.5,.5,.5},{.5,-.5,.5}},
                {{-.5,-.5,.5},{-.5,.5,.5},{-.5,.5,-.5},{-.5,-.5,-.5}},{{-.5,.5,-.5},{-.5,.5,.5},{.5,.5,.5},{.5,.5,-.5}},
                {{-.5,-.5,.5},{-.5,-.5,-.5},{.5,-.5,-.5},{.5,-.5,.5}},{{.5,-.5,.5},{.5,.5,.5},{-.5,.5,.5},{-.5,-.5,.5}},
                {{-.5,-.5,-.5},{-.5,.5,-.5},{.5,.5,-.5},{.5,-.5,-.5}}};
            glBegin(GL_QUADS); for(int f=0;f<6;++f) { glNormal3d(normals[f].x,normals[f].y,normals[f].z); for(int i=0;i<4;++i) { glTexCoord2d((i==1||i==2)?1:0,(i>=2)?1:0); glVertex3d(faces[f][i].x,faces[f][i].y,faces[f][i].z); } } glEnd(); return;
        }
        if(mesh==1 || mesh==3) { // sphere or capsule
            const int count=mesh==1?1:2;
            for(int cap=0;cap<count;++cap) {
                const double centerY=mesh==1?0:(cap==0?-.5:.5);
                glBegin(GL_TRIANGLES);
                for(int j=0;j<stacks;++j) for(int i=0;i<slices;++i) {
                    const double v0=-1.57079632679+3.14159265359*j/stacks, v1=-1.57079632679+3.14159265359*(j+1)/stacks;
                    const double u0=6.28318530718*i/slices,u1=6.28318530718*(i+1)/slices;
                    auto point=[&](double u,double v){ Vec3d n{std::cos(v)*std::cos(u),std::sin(v),std::cos(v)*std::sin(u)}; return std::pair<Vec3d,Vec3d>{n,{n.x*.5,centerY+n.y*.5,n.z*.5}}; };
                    auto a=point(u0,v0),b=point(u1,v0),c=point(u1,v1),d=point(u0,v1);
                    auto emit=[](auto& q,double u,double v){glNormal3d(q.first.x,q.first.y,q.first.z);glTexCoord2d(u,v);glVertex3d(q.second.x,q.second.y,q.second.z);};
                    emit(a,double(i)/slices,double(j)/stacks);emit(b,double(i+1)/slices,double(j)/stacks);emit(c,double(i+1)/slices,double(j+1)/stacks);
                    emit(a,double(i)/slices,double(j)/stacks);emit(c,double(i+1)/slices,double(j+1)/stacks);emit(d,double(i)/slices,double(j+1)/stacks);
                }
                glEnd();
            }
            if(mesh==3) { glBegin(GL_QUAD_STRIP); for(int i=0;i<=slices;++i){double a=6.28318530718*i/slices,x=.5*std::cos(a),z=.5*std::sin(a);glNormal3d(std::cos(a),0,std::sin(a));glTexCoord2d(double(i)/slices,0);glVertex3d(x,-.5,z);glTexCoord2d(double(i)/slices,1);glVertex3d(x,.5,z);}glEnd(); }
            return;
        }
        if(mesh==2) { // capped unit cylinder, axis Y
            glBegin(GL_TRIANGLES);
            for(int i=0;i<slices;++i) {
                double a=6.28318530718*i/slices,b=6.28318530718*(i+1)/slices;
                Vec3d p{.5*std::cos(a),-.5,.5*std::sin(a)},q{.5*std::cos(b),-.5,.5*std::sin(b)},r{q.x,.5,q.z},s{p.x,.5,p.z};
                glNormal3d(std::cos(a),0,std::sin(a)); glTexCoord2d(double(i)/slices,0); glVertex3d(p.x,p.y,p.z); glTexCoord2d(double(i+1)/slices,0); glVertex3d(q.x,q.y,q.z); glTexCoord2d(double(i+1)/slices,1); glVertex3d(r.x,r.y,r.z);
                glTexCoord2d(double(i)/slices,0); glVertex3d(p.x,p.y,p.z); glTexCoord2d(double(i+1)/slices,1); glVertex3d(r.x,r.y,r.z); glTexCoord2d(double(i)/slices,1); glVertex3d(s.x,s.y,s.z);
            } glEnd();
            for(int sign:{-1,1}) { glBegin(GL_TRIANGLE_FAN); glNormal3d(0,sign,0); glVertex3d(0,.5*sign,0); for(int i=0;i<=slices;++i){double a=6.28318530718*i/slices;glTexCoord2d(.5+.5*std::cos(a),.5+.5*std::sin(a));glVertex3d(.5*std::cos(a),.5*sign,.5*std::sin(a));} glEnd(); }
            return;
        }
        if(mesh==4) { glBegin(GL_QUADS);glNormal3d(0,1,0);glTexCoord2d(0,0);glVertex3d(-.5,0,-.5);glTexCoord2d(0,1);glVertex3d(-.5,0,.5);glTexCoord2d(1,1);glVertex3d(.5,0,.5);glTexCoord2d(1,0);glVertex3d(.5,0,-.5);glEnd(); }
    }
    void drawModel(const Model& m,Vec3d pos,Vec3d rot,Vec3d scale,Vec3d tint,double alpha,unsigned overrideTexture) {
        prepare(); glPushMatrix(); glTranslated(pos.x,pos.y,pos.z);glRotated(rot.y,0,1,0);glRotated(rot.x,1,0,0);glRotated(rot.z,0,0,1);glScaled(scale.x,scale.y,scale.z);
        for(const auto& part:m.parts) { const unsigned tex=overrideTexture?overrideTexture:part.texture; glColor4d(part.rgb.x*tint.x,part.rgb.y*tint.y,part.rgb.z*tint.z,alpha); if(tex){glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,tex);}else glDisable(GL_TEXTURE_2D);glBegin(GL_TRIANGLES);for(const auto& v:part.vertices)vertex(v);glEnd(); }
        glDisable(GL_TEXTURE_2D);glPopMatrix();
    }
    void drawPrimitive(int mesh,Vec3d pos,Vec3d rot,Vec3d scale,Vec3d tint,double alpha,unsigned tex) {
        if(mesh<0||mesh>4) throw std::runtime_error("mesh inválida"); prepare(); glPushMatrix();glTranslated(pos.x,pos.y,pos.z);glRotated(rot.y,0,1,0);glRotated(rot.x,1,0,0);glRotated(rot.z,0,0,1);glScaled(scale.x,scale.y,scale.z);glColor4d(tint.x,tint.y,tint.z,alpha);if(tex){glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,tex);}else glDisable(GL_TEXTURE_2D);emitPrimitive(mesh);glDisable(GL_TEXTURE_2D);glPopMatrix();
    }
};

Render3D::Render3D():impl(std::make_unique<Impl>()) {}
Render3D::~Render3D()=default;
Render3D::Render3D(Render3D&&) noexcept=default;
Render3D& Render3D::operator=(Render3D&&) noexcept=default;

void Render3D::beginFrame(double elapsedSeconds) {
    impl->time=elapsedSeconds; impl->calls=0; impl->camera=Camera{}; impl->ambient={0.35,0.35,0.4}; impl->lights.clear(); impl->projectionReady=false;
    impl->restore2D();
}
void Render3D::endFrame() { impl->restore2D(); }
std::size_t Render3D::drawCalls() const { return impl->calls; }

void Render3D::registerBindings(VM& vm,doodle::platform::Resources& resources,ProgramContextProvider context,TextureProvider texture) {
    impl->resources=&resources;impl->context=std::move(context);impl->texture=std::move(texture);
    vm.constants["mesh_cube"]=Value(0.0);vm.constants["mesh_sphere"]=Value(1.0);vm.constants["mesh_cylinder"]=Value(2.0);vm.constants["mesh_capsule"]=Value(3.0);vm.constants["mesh_plane"]=Value(4.0);
    vm.constants["lt_directional"]=Value(0.0);vm.constants["lt_point"]=Value(1.0);vm.constants["lt_spot"]=Value(2.0);
    vm.addNative("camera_set",[this](Instance&,std::vector<Value>& a){impl->camera.pos=vectorArg(a,0,"camera_set");impl->camera.target=vectorArg(a,1,"camera_set");impl->camera.fov=a.size()>2?number(a,2,"camera_set",60):60;impl->camera.orthoWidth=0;impl->projectionReady=false;return Value();});
    vm.addNative("camera_set_ortho",[this](Instance&,std::vector<Value>& a){const double w=number(a,2,"camera_set_ortho",0);if(w<=0)throw std::runtime_error("camera_set_ortho: largura deve ser positiva");impl->camera.pos=vectorArg(a,0,"camera_set_ortho");impl->camera.target=vectorArg(a,1,"camera_set_ortho");impl->camera.orthoWidth=w;impl->projectionReady=false;return Value();});
    vm.addNative("light_ambient",[this](Instance&,std::vector<Value>& a){impl->ambient=color(static_cast<std::uint32_t>(number(a,0,"light_ambient",0)));impl->projectionReady=false;return Value();});
    auto addLight=[this](int type,Vec3d pos,Vec3d dir,std::uint32_t rgb,double range,double angle,double intensity){impl->lights.push_back({type,pos,dir,color(rgb,intensity),range,angle});impl->projectionReady=false;};
    vm.addNative("light_directional",[this,addLight](Instance&,std::vector<Value>& a){addLight(0,{},vectorArg(a,0,"light_directional"),static_cast<std::uint32_t>(number(a,1,"light_directional",0)),0,0,number(a,2,"light_directional",1));return Value();});
    vm.addNative("light_point",[this,addLight](Instance&,std::vector<Value>& a){addLight(1,vectorArg(a,0,"light_point"),{},static_cast<std::uint32_t>(number(a,1,"light_point",0)),number(a,2,"light_point",20),0,number(a,3,"light_point",1));return Value();});
    vm.addNative("light_spot",[this,addLight](Instance&,std::vector<Value>& a){addLight(2,vectorArg(a,0,"light_spot"),vectorArg(a,1,"light_spot"),static_cast<std::uint32_t>(number(a,2,"light_spot",0)),number(a,3,"light_spot",20),number(a,4,"light_spot",45),number(a,5,"light_spot",1));return Value();});
    vm.addNative("shader_set",[this](Instance&,std::vector<Value>& a){const auto* name=a.empty()?nullptr:std::get_if<std::string>(&a[0]);impl->ps1=name&&*name=="ps1";glShadeModel(impl->ps1?GL_FLAT:GL_SMOOTH);return Value(impl->ps1||(name&&*name=="padrao"));});
    vm.addNative("draw_mesh",[this](Instance&,std::vector<Value>& a){
        if(a.size()<4)throw std::runtime_error("draw_mesh espera malha, posição, rotação e escala");
        const bool isModel=std::holds_alternative<std::string>(a[0]);
        const Vec3d pos=vectorArg(a,1,"draw_mesh"),rot=vectorArg(a,2,"draw_mesh");
        Vec3d scale; if(auto p=std::get_if<Vec3>(&a[3]))scale={p->x,p->y,p->z};else {const double s=number(a,3,"draw_mesh",1);scale={s,s,s};}
        const auto tint=a.size()>4?color(static_cast<std::uint32_t>(number(a,4,"draw_mesh",0xFFFFFF))):Vec3d{1,1,1};
        const double alpha=a.size()>6?std::clamp(number(a,6,"draw_mesh",1),0.0,1.0):1.0;
        unsigned tex=0;if(a.size()>5&&std::holds_alternative<std::string>(a[5])&&!std::get<std::string>(a[5]).empty())tex=impl->texture?impl->texture(std::get<std::string>(a[5])):0;
        if(isModel)impl->drawModel(impl->model(std::get<std::string>(a[0])),pos,rot,scale,tint,alpha,tex);
        else impl->drawPrimitive(static_cast<int>(number(a,0,"draw_mesh",0)),pos,rot,scale,tint,alpha,tex);
        ++impl->calls;
        impl->restore2D();
        return Value();
    });
    vm.addNative("draw_mesh_mix",[this](Instance&,std::vector<Value>& a){
        if(a.size()<8)throw std::runtime_error("draw_mesh_mix espera dois modelos, interpolação e transformações");
        auto& left=impl->model(stringArg(a,0,"draw_mesh_mix"));auto& right=impl->model(stringArg(a,1,"draw_mesh_mix"));const double t=std::clamp(number(a,2,"draw_mesh_mix",0),0.0,1.0);
        if(left.parts.size()!=right.parts.size())throw std::runtime_error("modelos incompatíveis para draw_mesh_mix");
        const Vec3d pos=vectorArg(a,3,"draw_mesh_mix"),rot=vectorArg(a,4,"draw_mesh_mix");Vec3d scale;if(auto p=std::get_if<Vec3>(&a[5]))scale={p->x,p->y,p->z};else{double s=number(a,5,"draw_mesh_mix",1);scale={s,s,s};}
        const auto tint=color(static_cast<std::uint32_t>(number(a,6,"draw_mesh_mix",0xFFFFFF)));const unsigned tex=a.size()>7&&impl->texture?impl->texture(stringArg(a,7,"draw_mesh_mix")):0;
        impl->prepare();glPushMatrix();glTranslated(pos.x,pos.y,pos.z);glRotated(rot.y,0,1,0);glRotated(rot.x,1,0,0);glRotated(rot.z,0,0,1);glScaled(scale.x,scale.y,scale.z);
        for(std::size_t p=0;p<left.parts.size();++p){if(left.parts[p].vertices.size()!=right.parts[p].vertices.size())throw std::runtime_error("malhas incompatíveis para draw_mesh_mix");const auto id=tex?tex:left.parts[p].texture;const auto& material=left.parts[p].rgb;glColor3d(tint.x*material.x,tint.y*material.y,tint.z*material.z);if(id){glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,id);}else glDisable(GL_TEXTURE_2D);glBegin(GL_TRIANGLES);for(std::size_t i=0;i<left.parts[p].vertices.size();++i){const auto& x=left.parts[p].vertices[i];const auto& y=right.parts[p].vertices[i];glNormal3d(x.normal.x+(y.normal.x-x.normal.x)*t,x.normal.y+(y.normal.y-x.normal.y)*t,x.normal.z+(y.normal.z-x.normal.z)*t);glTexCoord2d(x.u,x.v);glVertex3d(x.pos.x+(y.pos.x-x.pos.x)*t,x.pos.y+(y.pos.y-x.pos.y)*t,x.pos.z+(y.pos.z-x.pos.z)*t);}glEnd();}glDisable(GL_TEXTURE_2D);glPopMatrix();++impl->calls;impl->restore2D();return Value();
    });
}

} // namespace doodle::linux_gl

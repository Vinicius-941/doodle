#include "linux_render3d.h"

#include "../sdk/obj.h"

#include <SDL.h>
#include <SDL_opengl.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <map>
#include <stdexcept>
#include <utility>

namespace doodle::linux_gl {
namespace fs = std::filesystem;

using CreateShaderFn=GLuint (APIENTRY*)(GLenum); using ShaderSourceFn=void (APIENTRY*)(GLuint,GLsizei,const char* const*,const GLint*);
using CompileShaderFn=void (APIENTRY*)(GLuint); using GetShaderivFn=void (APIENTRY*)(GLuint,GLenum,GLint*);
using GetShaderLogFn=void (APIENTRY*)(GLuint,GLsizei,GLsizei*,char*); using CreateProgramFn=GLuint (APIENTRY*)();
using AttachShaderFn=void (APIENTRY*)(GLuint,GLuint); using LinkProgramFn=void (APIENTRY*)(GLuint);
using GetProgramivFn=void (APIENTRY*)(GLuint,GLenum,GLint*); using GetProgramLogFn=void (APIENTRY*)(GLuint,GLsizei,GLsizei*,char*);
using UseProgramFn=void (APIENTRY*)(GLuint); using GetUniformFn=GLint (APIENTRY*)(GLuint,const char*);
using Uniform1iFn=void (APIENTRY*)(GLint,GLint); using Uniform1fFn=void (APIENTRY*)(GLint,GLfloat);
using Uniform1fvFn=void (APIENTRY*)(GLint,GLsizei,const GLfloat*); using Uniform2fFn=void (APIENTRY*)(GLint,GLfloat,GLfloat);
struct ShaderApi { CreateShaderFn createShader=nullptr; ShaderSourceFn source=nullptr; CompileShaderFn compile=nullptr; GetShaderivFn shaderiv=nullptr; GetShaderLogFn shaderlog=nullptr; CreateProgramFn createProgram=nullptr; AttachShaderFn attach=nullptr; LinkProgramFn link=nullptr; GetProgramivFn programiv=nullptr; GetProgramLogFn programlog=nullptr; UseProgramFn use=nullptr; GetUniformFn uniform=nullptr; Uniform1iFn uniform1i=nullptr; Uniform1fFn uniform1f=nullptr; Uniform1fvFn uniform1fv=nullptr; Uniform2fFn uniform2f=nullptr; bool load(){createShader=(CreateShaderFn)SDL_GL_GetProcAddress("glCreateShader");source=(ShaderSourceFn)SDL_GL_GetProcAddress("glShaderSource");compile=(CompileShaderFn)SDL_GL_GetProcAddress("glCompileShader");shaderiv=(GetShaderivFn)SDL_GL_GetProcAddress("glGetShaderiv");shaderlog=(GetShaderLogFn)SDL_GL_GetProcAddress("glGetShaderInfoLog");createProgram=(CreateProgramFn)SDL_GL_GetProcAddress("glCreateProgram");attach=(AttachShaderFn)SDL_GL_GetProcAddress("glAttachShader");link=(LinkProgramFn)SDL_GL_GetProcAddress("glLinkProgram");programiv=(GetProgramivFn)SDL_GL_GetProcAddress("glGetProgramiv");programlog=(GetProgramLogFn)SDL_GL_GetProcAddress("glGetProgramInfoLog");use=(UseProgramFn)SDL_GL_GetProcAddress("glUseProgram");uniform=(GetUniformFn)SDL_GL_GetProcAddress("glGetUniformLocation");uniform1i=(Uniform1iFn)SDL_GL_GetProcAddress("glUniform1i");uniform1f=(Uniform1fFn)SDL_GL_GetProcAddress("glUniform1f");uniform1fv=(Uniform1fvFn)SDL_GL_GetProcAddress("glUniform1fv");uniform2f=(Uniform2fFn)SDL_GL_GetProcAddress("glUniform2f");return createShader&&source&&compile&&shaderiv&&shaderlog&&createProgram&&attach&&link&&programiv&&programlog&&use&&uniform&&uniform1i&&uniform1f&&uniform1fv&&uniform2f;}};
static ShaderApi shaderApi;
struct Shader { GLuint program=0; GLint lights=-1,ranges=-1,tex=-1,useTexture=-1,time=-1,snap=-1; };
static constexpr const char* shaderHeader=R"GLSL(#version 120
uniform int lightCount; uniform float lightRange[8]; uniform sampler2D tex; uniform int useTexture; uniform float time; uniform vec2 snapGrid;
varying vec3 vPos; varying vec3 vNormal; varying vec4 vColor; varying vec2 vUV;
vec3 lighting(vec3 p,vec3 n){vec3 sum=gl_LightModel.ambient.rgb;for(int i=0;i<8;i++){if(i>=lightCount)break;vec4 lp=gl_LightSource[i].position;vec3 l=lp.xyz-p*lp.w;float d=length(l);l/=max(d,0.0001);float att=1.0;if(lp.w!=0.0){float x=d/max(lightRange[i],0.01);att=clamp(1.0-x*x,0.0,1.0);att*=att;float c=gl_LightSource[i].spotCosCutoff;if(c>=0.0)att*=smoothstep(c,mix(c,1.0,0.25),dot(-l,normalize(gl_LightSource[i].spotDirection)));}sum+=gl_LightSource[i].diffuse.rgb*max(dot(n,l),0.0)*att;}return sum;}
)GLSL";
static const char* defaultVert="void main(){vec4 eye=gl_ModelViewMatrix*gl_Vertex;vPos=eye.xyz;vNormal=gl_NormalMatrix*gl_Normal;vColor=gl_Color;vUV=gl_MultiTexCoord0.xy;gl_Position=gl_ProjectionMatrix*eye;}";
static const char* defaultFrag="void main(){vec4 c=vColor;if(useTexture!=0)c*=texture2D(tex,vUV);if(c.a<0.01)discard;gl_FragColor=vec4(c.rgb*lighting(vPos,normalize(vNormal)),c.a);}";
static const char* ps1Vert="varying vec3 vUVw;void main(){vec4 eye=gl_ModelViewMatrix*gl_Vertex;vec4 clip=gl_ProjectionMatrix*eye;if(clip.w>0.0){vec2 px=floor((clip.xy/clip.w*0.5+0.5)*snapGrid+0.5);clip.xy=(px/snapGrid*2.0-1.0)*clip.w;}gl_Position=clip;vColor=vec4(gl_Color.rgb*lighting(eye.xyz,normalize(gl_NormalMatrix*gl_Normal)),gl_Color.a);vUVw=vec3(gl_MultiTexCoord0.xy*clip.w,clip.w);}";
static const char* ps1Frag="varying vec3 vUVw;void main(){vec4 c=vColor;if(useTexture!=0)c*=texture2D(tex,vUVw.xy/vUVw.z);if(c.a<0.01)discard;gl_FragColor=c;}";
using DeleteGlObject = void (APIENTRY*)(GLuint);
static void deleteProgram(GLuint program) {
    auto destroy = reinterpret_cast<DeleteGlObject>(SDL_GL_GetProcAddress("glDeleteProgram"));
    if (destroy && program) destroy(program);
}
static Shader buildShader(const std::string& name,const std::string& vert,const std::string& frag) {
    auto discard = reinterpret_cast<DeleteGlObject>(SDL_GL_GetProcAddress("glDeleteShader"));
    if (!discard) throw std::runtime_error("glDeleteShader ausente");
    Shader sh;
    sh.program = shaderApi.createProgram();
    auto stage = [&](GLenum type,const std::string& body) {
        std::string src = std::string(shaderHeader)+body;
        const char* p = src.c_str();
        GLuint shader = shaderApi.createShader(type);
        shaderApi.source(shader,1,&p,nullptr);
        shaderApi.compile(shader);
        GLint ok=0; shaderApi.shaderiv(shader,GL_COMPILE_STATUS,&ok);
        if (!ok) {
            char log[2048]={};
            shaderApi.shaderlog(shader,sizeof log,nullptr,log);
            discard(shader);
            throw std::runtime_error("shader "+name+": "+log);
        }
        shaderApi.attach(sh.program,shader);
        discard(shader); // GL retains the attached shader until the program is deleted.
    };
    try {
        stage(GL_VERTEX_SHADER,vert); stage(GL_FRAGMENT_SHADER,frag);
        shaderApi.link(sh.program);
        GLint ok=0; shaderApi.programiv(sh.program,GL_LINK_STATUS,&ok);
        if (!ok) {
            char log[2048]={};
            shaderApi.programlog(sh.program,sizeof log,nullptr,log);
            throw std::runtime_error("shader "+name+": "+log);
        }
    } catch (...) {
        deleteProgram(sh.program);
        throw;
    }
    sh.lights=shaderApi.uniform(sh.program,"lightCount");
    sh.ranges=shaderApi.uniform(sh.program,"lightRange");
    sh.tex=shaderApi.uniform(sh.program,"tex");
    sh.useTexture=shaderApi.uniform(sh.program,"useTexture");
    sh.time=shaderApi.uniform(sh.program,"time");
    sh.snap=shaderApi.uniform(sh.program,"snapGrid");
    return sh;
}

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
    ImageProvider image;
    Camera camera;
    Vec3d ambient{0.35,0.35,0.4};
    std::vector<Light> lights;
    double time=0;
    std::size_t triangles=0; float nearFog=0,farFog=0,fogRgb[4]={0,0,0,1};
    std::size_t calls=0;
    std::size_t terrainCalls=0;
    bool projectionReady=false;
    bool ps1=false;
    bool shadersOk=false;
    std::map<std::string,Shader> shaders;
    Shader* activeShader=nullptr;
    std::map<std::string,Model> models;

    void releaseShaders() {
        for (auto& item:shaders) deleteProgram(item.second.program);
        shaders.clear();
        activeShader = nullptr;
        shadersOk = false;
    }
    ~Impl() { releaseShaders(); }
    void initializeShaders() {
        shadersOk=shaderApi.load();
        if (!shadersOk) return;
        try {
            shaders.emplace("padrao",buildShader("padrao",defaultVert,defaultFrag));
            shaders.emplace("ps1",buildShader("ps1",ps1Vert,ps1Frag));
            activeShader=&shaders.at("padrao");
        } catch (const std::exception&) {
            releaseShaders();
        }
    }
    void selectShader(const std::string& name){if(!shadersOk)return;if(name=="padrao"||name=="ps1"){activeShader=&shaders.at(name);ps1=name=="ps1";return;}const std::string key=(context?context().saveNamespace():std::string())+"/"+name;auto it=shaders.find(key);if(it==shaders.end()){auto read=[&](const std::string& ext,const char* fallback){doodle::platform::Bytes bytes;if(!resources||!resources->read(name+ext,bytes))return std::string(fallback);return std::string(bytes.begin(),bytes.end());};auto vert=read(".vert",defaultVert),frag=read(".frag",defaultFrag);if(vert==defaultVert&&frag==defaultFrag)throw std::runtime_error("shader não encontrado: "+name+".vert/.frag");it=shaders.emplace(key,buildShader(name,vert,frag)).first;}activeShader=&it->second;ps1=false;}
    void setTextureUniform(bool enabled){if(shadersOk&&activeShader){shaderApi.uniform1i(activeShader->useTexture,enabled?1:0);}}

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
        if(shadersOk&&activeShader){shaderApi.use(activeShader->program);GLfloat ranges[8]={};for(std::size_t i=0;i<std::min<std::size_t>(8,active.size());++i)ranges[i]=GLfloat(std::max(.01,active[i].range));shaderApi.uniform1i(activeShader->lights,GLint(std::min<std::size_t>(8,active.size())));shaderApi.uniform1fv(activeShader->ranges,8,ranges);shaderApi.uniform1i(activeShader->tex,0);shaderApi.uniform1f(activeShader->time,GLfloat(time));shaderApi.uniform2f(activeShader->snap,320,180);}
    }
    void prepare() {
        if(!projectionReady) {
            if(farFog>nearFog){
                glEnable(GL_FOG);glFogi(GL_FOG_MODE,GL_LINEAR);glFogfv(GL_FOG_COLOR,fogRgb);
                glFogf(GL_FOG_START,nearFog);glFogf(GL_FOG_END,farFog);
            }
            glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS); glEnable(GL_LIGHTING); glEnable(GL_NORMALIZE);
            glEnable(GL_COLOR_MATERIAL); glColorMaterial(GL_FRONT_AND_BACK,GL_AMBIENT_AND_DIFFUSE);
            setProjection();
        }
    }
    void restore2D() {
        glDisable(GL_FOG);
        if(shadersOk)shaderApi.use(0);glDisable(GL_TEXTURE_2D); glDisable(GL_DEPTH_TEST); glDisable(GL_LIGHTING);
        glDisable(GL_CULL_FACE); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(1,1,1,1);
        glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0,320,180,0,-1000,1000);
        glMatrixMode(GL_MODELVIEW); glLoadIdentity();
        projectionReady=false;
        // A subsequent draw_mesh must rebuild the camera projection after this 2D restore.
        projectionReady=false;
    }
    static void vertex(const ObjVertex& v) {
        glNormal3d(v.normal.x,v.normal.y,v.normal.z); glTexCoord2d(v.u,v.v); glVertex3d(v.pos.x,v.pos.y,v.pos.z);
    }
    void emitPrimitive(int mesh) {
        constexpr unsigned tris[]={12,360,72,756,2};
        if(mesh>=0&&mesh<5)triangles+=tris[mesh];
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
    void checkTriangles(std::size_t n)const{
        if(n>524288||triangles>524288-n)throw std::runtime_error("Limite de 524288 triângulos");
    }
    void drawModel(const Model& m,Vec3d pos,Vec3d rot,Vec3d scale,Vec3d tint,double alpha,unsigned overrideTexture) {
        std::size_t total=0;for(const auto& part:m.parts)total+=part.vertices.size()/3;checkTriangles(total);
        prepare(); glPushMatrix(); glTranslated(pos.x,pos.y,pos.z);glRotated(rot.y,0,1,0);glRotated(rot.x,1,0,0);glRotated(rot.z,0,0,1);glScaled(scale.x,scale.y,scale.z);
        for(const auto& part:m.parts) { triangles+=part.vertices.size()/3; const unsigned tex=overrideTexture?overrideTexture:part.texture; setTextureUniform(tex!=0);glColor4d(part.rgb.x*tint.x,part.rgb.y*tint.y,part.rgb.z*tint.z,alpha); if(tex){glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,tex);}else glDisable(GL_TEXTURE_2D);glBegin(GL_TRIANGLES);for(const auto& v:part.vertices)vertex(v);glEnd(); }
        glDisable(GL_TEXTURE_2D);glPopMatrix();
    }
    void drawPrimitive(int mesh,Vec3d pos,Vec3d rot,Vec3d scale,Vec3d tint,double alpha,unsigned tex) {
        if(mesh<0||mesh>4) throw std::runtime_error("mesh inválida");constexpr unsigned budget[]={12,360,72,756,2};checkTriangles(budget[mesh]); prepare(); glPushMatrix();glTranslated(pos.x,pos.y,pos.z);glRotated(rot.y,0,1,0);glRotated(rot.x,1,0,0);glRotated(rot.z,0,0,1);glScaled(scale.x,scale.y,scale.z);setTextureUniform(tex!=0);glColor4d(tint.x,tint.y,tint.z,alpha);if(tex){glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,tex);}else glDisable(GL_TEXTURE_2D);emitPrimitive(mesh);glDisable(GL_TEXTURE_2D);glPopMatrix();
    }
    using Grid = std::vector<std::vector<double>>;
    static Grid readGrid(const std::shared_ptr<Array>& rows,const char* name) {
        Grid g;
        if(!rows||rows->size()<2) return g;
        for(const auto& rowValue:*rows) {
            const auto* row=std::get_if<std::shared_ptr<Array>>(&rowValue);
            if(!row||(*row)->size()<2) throw std::runtime_error(std::string(name)+": cada linha precisa de 2+ números");
            g.emplace_back();
            for(const auto& value:**row) {
                const auto* n=std::get_if<double>(&value);
                if(!n) throw std::runtime_error(std::string(name)+": cada valor precisa ser numérico");
                g.back().push_back(*n);
            }
            if(g.back().size()!=g.front().size()) throw std::runtime_error(std::string(name)+": todas as linhas precisam do mesmo tamanho");
        }
        return g;
    }
    static double sample(const Grid& g,double u,double v) {
        const double fx=u*(g.front().size()-1),fz=v*(g.size()-1);
        const std::size_t j=std::min(static_cast<std::size_t>(fx),g.front().size()-2),i=std::min(static_cast<std::size_t>(fz),g.size()-2);
        const double tx=fx-j,tz=fz-i;
        return (g[i][j]*(1-tx)+g[i][j+1]*tx)*(1-tz)+(g[i+1][j]*(1-tx)+g[i+1][j+1]*tx)*tz;
    }
    void terrain(const std::shared_ptr<Array>& input,Vec3d pos,Vec3d size,double tiling,Vec3d tint,unsigned tex,const Grid* mask) {
        Grid h=readGrid(input,"heights");
        if(h.empty()) h.assign(33,std::vector<double>(33,0));
        const std::size_t rows=h.size(),cols=h.front().size();
        auto vertex=[&](std::size_t i,std::size_t j,bool masked) {
            auto point=[&](std::size_t r,std::size_t c){return Vec3d{(double(c)/(cols-1)-.5)*size.x,h[r][c]*size.y,(double(r)/(rows-1)-.5)*size.z};};
            const Vec3d dx=point(i,std::min(j+1,cols-1))-point(i,j?j-1:0);
            const Vec3d dz=point(std::min(i+1,rows-1),j)-point(i?i-1:0,j);
            const Vec3d n=normalized(cross(dz,dx));
            const double u=double(j)/(cols-1),v=double(i)/(rows-1); const Vec3d p=point(i,j);
            glColor4d(tint.x,tint.y,tint.z,masked?sample(*mask,u,v):1);
            glNormal3d(n.x,n.y,n.z); glTexCoord2d(u*tiling,v*tiling); glVertex3d(p.x,p.y,p.z);
        };
        checkTriangles((rows-1)*(cols-1)*2);
        prepare(); glPushMatrix(); glTranslated(pos.x,pos.y,pos.z);
        setTextureUniform(tex!=0);if(tex){glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,tex);}else glDisable(GL_TEXTURE_2D);
        if(mask) { glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDepthFunc(GL_LEQUAL); }
        glBegin(GL_TRIANGLES);
        for(std::size_t i=0;i+1<rows;++i) for(std::size_t j=0;j+1<cols;++j) {
            triangles+=2;vertex(i,j,mask);vertex(i+1,j,mask);vertex(i,j+1,mask);
            vertex(i,j+1,mask);vertex(i+1,j,mask);vertex(i+1,j+1,mask);
        }
        glEnd();
        if(mask) glDepthFunc(GL_LESS);
        glDisable(GL_TEXTURE_2D);glPopMatrix();
    }
};

Render3D::Render3D():impl(std::make_unique<Impl>()) {}
Render3D::~Render3D()=default;
Render3D::Render3D(Render3D&&) noexcept=default;
Render3D& Render3D::operator=(Render3D&&) noexcept=default;

void Render3D::beginFrame(double elapsedSeconds) {
    impl->triangles=0;impl->farFog=0;impl->time=elapsedSeconds; impl->calls=0; impl->terrainCalls=0; impl->camera=Camera{}; impl->ambient={0.35,0.35,0.4}; impl->lights.clear(); impl->projectionReady=false;impl->activeShader=impl->shadersOk?&impl->shaders.at("padrao"):nullptr;impl->ps1=false;
    impl->restore2D();
}
void Render3D::endFrame() { impl->restore2D(); }
std::size_t Render3D::triangles() const {return impl->triangles;}
std::size_t Render3D::drawCalls() const { return impl->calls; }
std::size_t Render3D::terrainDrawCalls() const { return impl->terrainCalls; }

void Render3D::registerBindings(VM& vm,doodle::platform::Resources& resources,ProgramContextProvider context,TextureProvider texture,ImageProvider image) {
    impl->resources=&resources;impl->context=std::move(context);impl->texture=std::move(texture);impl->image=std::move(image);impl->initializeShaders();
    vm.constants["mesh_cube"]=Value(0.0);vm.constants["mesh_sphere"]=Value(1.0);vm.constants["mesh_cylinder"]=Value(2.0);vm.constants["mesh_capsule"]=Value(3.0);vm.constants["mesh_plane"]=Value(4.0);
    vm.constants["lt_directional"]=Value(0.0);vm.constants["lt_point"]=Value(1.0);vm.constants["lt_spot"]=Value(2.0);
    vm.addNative("camera_set",[this](Instance&,std::vector<Value>& a){impl->camera.pos=vectorArg(a,0,"camera_set");impl->camera.target=vectorArg(a,1,"camera_set");impl->camera.fov=a.size()>2?number(a,2,"camera_set",60):60;impl->camera.orthoWidth=0;impl->projectionReady=false;return Value();});
    vm.addNative("camera_set_ortho",[this](Instance&,std::vector<Value>& a){const double w=number(a,2,"camera_set_ortho",0);if(w<=0)throw std::runtime_error("camera_set_ortho: largura deve ser positiva");impl->camera.pos=vectorArg(a,0,"camera_set_ortho");impl->camera.target=vectorArg(a,1,"camera_set_ortho");impl->camera.orthoWidth=w;impl->projectionReady=false;return Value();});
    vm.addNative("light_ambient",[this](Instance&,std::vector<Value>& a){impl->ambient=color(static_cast<std::uint32_t>(number(a,0,"light_ambient",0)));impl->projectionReady=false;return Value();});
    auto addLight=[this](int type,Vec3d pos,Vec3d dir,std::uint32_t rgb,double range,double angle,double intensity){impl->lights.push_back({type,pos,dir,color(rgb,intensity),range,angle});impl->projectionReady=false;};
    vm.addNative("light_directional",[this,addLight](Instance&,std::vector<Value>& a){addLight(0,{},vectorArg(a,0,"light_directional"),static_cast<std::uint32_t>(number(a,1,"light_directional",0)),0,0,number(a,2,"light_directional",1));return Value();});
    vm.addNative("light_point",[this,addLight](Instance&,std::vector<Value>& a){addLight(1,vectorArg(a,0,"light_point"),{},static_cast<std::uint32_t>(number(a,1,"light_point",0)),number(a,2,"light_point",20),0,number(a,3,"light_point",1));return Value();});
    vm.addNative("light_spot",[this,addLight](Instance&,std::vector<Value>& a){addLight(2,vectorArg(a,0,"light_spot"),vectorArg(a,1,"light_spot"),static_cast<std::uint32_t>(number(a,2,"light_spot",0)),number(a,3,"light_spot",20),number(a,4,"light_spot",45),number(a,5,"light_spot",1));return Value();});
    vm.addNative("shader_set",[this](Instance&,std::vector<Value>& a){const auto* name=a.empty()?nullptr:std::get_if<std::string>(&a[0]);if(!impl->shadersOk)return Value(false);if(!name)throw std::runtime_error("shader_set espera nome");impl->selectShader(*name);glShadeModel(impl->ps1?GL_FLAT:GL_SMOOTH);impl->projectionReady=false;return Value(true);});
    vm.addNative("fog_set",[this](Instance&,std::vector<Value>& a){
        auto start=number(a,0,"fog_set",0),end=number(a,1,"fog_set",0);
        if(!std::isfinite(start)||!std::isfinite(end)||start<0||end<start)throw std::runtime_error("fog_set: intervalo inválido");
        auto rgb=color(static_cast<unsigned>(number(a,2,"fog_set",0xffffff)));
        impl->nearFog=start;impl->farFog=end;
        impl->fogRgb[0]=rgb.x;impl->fogRgb[1]=rgb.y;impl->fogRgb[2]=rgb.z;
        return Value();
    });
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
        std::size_t total=0;for(const auto& p:left.parts)total+=p.vertices.size()/3;impl->checkTriangles(total);
        if(left.parts.size()!=right.parts.size())throw std::runtime_error("modelos incompatíveis para draw_mesh_mix");
        const Vec3d pos=vectorArg(a,3,"draw_mesh_mix"),rot=vectorArg(a,4,"draw_mesh_mix");Vec3d scale;if(auto p=std::get_if<Vec3>(&a[5]))scale={p->x,p->y,p->z};else{double s=number(a,5,"draw_mesh_mix",1);scale={s,s,s};}
        const auto tint=color(static_cast<std::uint32_t>(number(a,6,"draw_mesh_mix",0xFFFFFF)));const unsigned tex=a.size()>7&&impl->texture?impl->texture(stringArg(a,7,"draw_mesh_mix")):0;
        impl->prepare();glPushMatrix();glTranslated(pos.x,pos.y,pos.z);glRotated(rot.y,0,1,0);glRotated(rot.x,1,0,0);glRotated(rot.z,0,0,1);glScaled(scale.x,scale.y,scale.z);
        for(std::size_t p=0;p<left.parts.size();++p){impl->triangles+=left.parts[p].vertices.size()/3;if(left.parts[p].vertices.size()!=right.parts[p].vertices.size())throw std::runtime_error("malhas incompatíveis para draw_mesh_mix");const auto id=tex?tex:left.parts[p].texture;const auto& material=left.parts[p].rgb;impl->setTextureUniform(id!=0);glColor3d(tint.x*material.x,tint.y*material.y,tint.z*material.z);if(id){glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,id);}else glDisable(GL_TEXTURE_2D);glBegin(GL_TRIANGLES);for(std::size_t i=0;i<left.parts[p].vertices.size();++i){const auto& x=left.parts[p].vertices[i];const auto& y=right.parts[p].vertices[i];glNormal3d(x.normal.x+(y.normal.x-x.normal.x)*t,x.normal.y+(y.normal.y-x.normal.y)*t,x.normal.z+(y.normal.z-x.normal.z)*t);glTexCoord2d(x.u,x.v);glVertex3d(x.pos.x+(y.pos.x-x.pos.x)*t,x.pos.y+(y.pos.y-x.pos.y)*t,x.pos.z+(y.pos.z-x.pos.z)*t);}glEnd();}glDisable(GL_TEXTURE_2D);glPopMatrix();++impl->calls;impl->restore2D();return Value();
    });
    vm.addNative("heightmap_read",[this](Instance&,std::vector<Value>& a){
        const std::string path=stringArg(a,0,"heightmap_read");
        int width=0,height=0;std::vector<std::uint32_t> pixels;
        if(!impl->image||!impl->image(path,width,height,pixels)||width<2||height<2||pixels.size()<std::size_t(width)*height)
            throw std::runtime_error("heightmap não encontrado ou inválido: "+path);
        const int step=std::max(1,(std::max(width,height)-1+63)/64);
        auto rows=std::make_shared<Array>();
        for(int y=0;y<height;y+=step){auto row=std::make_shared<Array>();for(int x=0;x<width;x+=step){const auto px=pixels[std::size_t(y)*width+x];const unsigned r=(px>>16)&255,g=(px>>8)&255,b=px&255;row->push_back(Value((r+g+b)/765.0));}rows->push_back(Value(row));}
        return Value(rows);
    });
    vm.addNative("draw_terrain",[this](Instance&,std::vector<Value>& a){
        if(a.size()<4)throw std::runtime_error("draw_terrain espera posição, tamanho, alturas e cor");
        const auto pos=vectorArg(a,0,"draw_terrain"),size=vectorArg(a,1,"draw_terrain");
        std::shared_ptr<Array> heights;if(a.size()>2)if(const auto* p=std::get_if<std::shared_ptr<Array>>(&a[2]))heights=*p;
        const auto tint=color(static_cast<std::uint32_t>(number(a,3,"draw_terrain",0xFFFFFF)));
        const double tiling=number(a,5,"draw_terrain",1);
        unsigned baseTexture=0;if(a.size()>4&&!std::get_if<std::monostate>(&a[4])&&std::holds_alternative<std::string>(a[4])&&!std::get<std::string>(a[4]).empty()&&impl->texture)baseTexture=impl->texture(std::get<std::string>(a[4]));
        impl->terrain(heights,pos,size,tiling,tint,baseTexture,nullptr);
        if(a.size()>6&&std::holds_alternative<std::string>(a[6])&&!std::get<std::string>(a[6]).empty()) {
            std::shared_ptr<Array> mask;if(a.size()>7)if(const auto* p=std::get_if<std::shared_ptr<Array>>(&a[7]))mask=*p;
            const auto grid=Impl::readGrid(mask,"máscara");
            if(!grid.empty()) {const auto tex=impl->texture?impl->texture(std::get<std::string>(a[6])):0;const double tile2=number(a,8,"draw_terrain",tiling);impl->terrain(heights,pos,size,tile2,{1,1,1},tex,&grid);}
        }
        ++impl->calls;++impl->terrainCalls;impl->restore2D();return Value();
    });
}

} // namespace doodle::linux_gl

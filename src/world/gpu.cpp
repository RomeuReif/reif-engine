#include "graphics.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <SDL3/SDL_opengl_glext.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <numeric>
#include <memory>
#include <stdexcept>
#include <utility>

namespace ri {
namespace {

constexpr int width=1280,height=720;
constexpr float nearPlane=.15f,farPlane=115.f,tanY=.56f,tanX=tanY*width/height;

template <class Fn> Fn bind(const char* name) {
    const auto method=reinterpret_cast<Fn>(SDL_GL_GetProcAddress(name));
    if(!method) throw std::runtime_error(std::string("OpenGL function unavailable: ")+name);
    return method;
}

struct GL {
    decltype(&glGetString) getString=bind<decltype(&glGetString)>("glGetString");
    decltype(&glGetError) getError=bind<decltype(&glGetError)>("glGetError");
    decltype(&glEnable) enable=bind<decltype(&glEnable)>("glEnable");
    decltype(&glViewport) viewport=bind<decltype(&glViewport)>("glViewport");
    decltype(&glClear) clear=bind<decltype(&glClear)>("glClear");
    decltype(&glClearColor) clearColor=bind<decltype(&glClearColor)>("glClearColor");
    decltype(&glDrawArrays) draw=bind<decltype(&glDrawArrays)>("glDrawArrays");
    decltype(&glReadPixels) read=bind<decltype(&glReadPixels)>("glReadPixels");
    decltype(&glDisable) disable=bind<decltype(&glDisable)>("glDisable");
    decltype(&glDepthMask) depthMask=bind<decltype(&glDepthMask)>("glDepthMask");
    decltype(&glBlendFunc) blendFunc=bind<decltype(&glBlendFunc)>("glBlendFunc");
    decltype(&glBindTexture) texture=bind<decltype(&glBindTexture)>("glBindTexture");
    decltype(&glGenTextures) genTextures=bind<decltype(&glGenTextures)>("glGenTextures");
    decltype(&glDeleteTextures) dropTextures=bind<decltype(&glDeleteTextures)>("glDeleteTextures");
    decltype(&glTexImage2D) textureImage=bind<decltype(&glTexImage2D)>("glTexImage2D");
    decltype(&glTexParameteri) textureParameter=bind<decltype(&glTexParameteri)>("glTexParameteri");
    decltype(&glDrawBuffer) drawBuffer=bind<decltype(&glDrawBuffer)>("glDrawBuffer");
    decltype(&glReadBuffer) readBuffer=bind<decltype(&glReadBuffer)>("glReadBuffer");
    PFNGLGENQUERIESPROC genQueries=bind<PFNGLGENQUERIESPROC>("glGenQueries");
    PFNGLDELETEQUERIESPROC dropQueries=bind<PFNGLDELETEQUERIESPROC>("glDeleteQueries");
    PFNGLQUERYCOUNTERPROC queryTimestamp=bind<PFNGLQUERYCOUNTERPROC>("glQueryCounter");
    PFNGLGETQUERYOBJECTUI64VPROC queryResult=bind<PFNGLGETQUERYOBJECTUI64VPROC>("glGetQueryObjectui64v");
    PFNGLGETQUERYIVPROC queryInfo=bind<PFNGLGETQUERYIVPROC>("glGetQueryiv");
    PFNGLACTIVETEXTUREPROC activeTexture=bind<PFNGLACTIVETEXTUREPROC>("glActiveTexture");
    PFNGLGENFRAMEBUFFERSPROC genFbo=bind<PFNGLGENFRAMEBUFFERSPROC>("glGenFramebuffers");
    PFNGLBINDFRAMEBUFFERPROC bindFbo=bind<PFNGLBINDFRAMEBUFFERPROC>("glBindFramebuffer");
    PFNGLDELETEFRAMEBUFFERSPROC dropFbo=bind<PFNGLDELETEFRAMEBUFFERSPROC>("glDeleteFramebuffers");
    PFNGLFRAMEBUFFERTEXTURE2DPROC framebufferTexture=bind<PFNGLFRAMEBUFFERTEXTURE2DPROC>("glFramebufferTexture2D");
    PFNGLCHECKFRAMEBUFFERSTATUSPROC framebufferStatus=bind<PFNGLCHECKFRAMEBUFFERSTATUSPROC>("glCheckFramebufferStatus");
    PFNGLUNIFORMMATRIX4FVPROC uniformMatrix=bind<PFNGLUNIFORMMATRIX4FVPROC>("glUniformMatrix4fv");
    PFNGLUNIFORM1IPROC uniformInt=bind<PFNGLUNIFORM1IPROC>("glUniform1i");
    PFNGLCREATESHADERPROC createShader=bind<PFNGLCREATESHADERPROC>("glCreateShader");
    PFNGLSHADERSOURCEPROC source=bind<PFNGLSHADERSOURCEPROC>("glShaderSource");
    PFNGLCOMPILESHADERPROC compile=bind<PFNGLCOMPILESHADERPROC>("glCompileShader");
    PFNGLGETSHADERIVPROC shaderStatus=bind<PFNGLGETSHADERIVPROC>("glGetShaderiv");
    PFNGLGETSHADERINFOLOGPROC shaderLog=bind<PFNGLGETSHADERINFOLOGPROC>("glGetShaderInfoLog");
    PFNGLDELETESHADERPROC dropShader=bind<PFNGLDELETESHADERPROC>("glDeleteShader");
    PFNGLCREATEPROGRAMPROC createProgram=bind<PFNGLCREATEPROGRAMPROC>("glCreateProgram");
    PFNGLATTACHSHADERPROC attach=bind<PFNGLATTACHSHADERPROC>("glAttachShader");
    PFNGLLINKPROGRAMPROC link=bind<PFNGLLINKPROGRAMPROC>("glLinkProgram");
    PFNGLGETPROGRAMIVPROC programStatus=bind<PFNGLGETPROGRAMIVPROC>("glGetProgramiv");
    PFNGLGETPROGRAMINFOLOGPROC programLog=bind<PFNGLGETPROGRAMINFOLOGPROC>("glGetProgramInfoLog");
    PFNGLUSEPROGRAMPROC useProgram=bind<PFNGLUSEPROGRAMPROC>("glUseProgram");
    PFNGLDELETEPROGRAMPROC dropProgram=bind<PFNGLDELETEPROGRAMPROC>("glDeleteProgram");
    PFNGLGENVERTEXARRAYSPROC genVao=bind<PFNGLGENVERTEXARRAYSPROC>("glGenVertexArrays");
    PFNGLBINDVERTEXARRAYPROC bindVao=bind<PFNGLBINDVERTEXARRAYPROC>("glBindVertexArray");
    PFNGLDELETEVERTEXARRAYSPROC dropVao=bind<PFNGLDELETEVERTEXARRAYSPROC>("glDeleteVertexArrays");
    PFNGLGENBUFFERSPROC genBuffer=bind<PFNGLGENBUFFERSPROC>("glGenBuffers");
    PFNGLBINDBUFFERPROC bindBuffer=bind<PFNGLBINDBUFFERPROC>("glBindBuffer");
    PFNGLBUFFERDATAPROC buffer=bind<PFNGLBUFFERDATAPROC>("glBufferData");
    PFNGLDELETEBUFFERSPROC dropBuffer=bind<PFNGLDELETEBUFFERSPROC>("glDeleteBuffers");
    PFNGLVERTEXATTRIBPOINTERPROC attribute=bind<PFNGLVERTEXATTRIBPOINTERPROC>("glVertexAttribPointer");
    PFNGLENABLEVERTEXATTRIBARRAYPROC enableAttribute=bind<PFNGLENABLEVERTEXATTRIBARRAYPROC>("glEnableVertexAttribArray");
    PFNGLGETUNIFORMLOCATIONPROC uniform=bind<PFNGLGETUNIFORMLOCATIONPROC>("glGetUniformLocation");
    PFNGLUNIFORM3FPROC uniform3=bind<PFNGLUNIFORM3FPROC>("glUniform3f");
};

constexpr auto vertexShader=R"(
#version 330 core
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec3 color;
layout(location=3) in vec2 material;
uniform vec3 camera;
uniform vec3 right;
uniform vec3 up;
uniform vec3 forward;
uniform vec3 projection;
out vec3 p;
out vec3 n;
out vec3 albedo;
out vec2 surface;
void main() {
    vec3 delta = position-camera;
    float z = dot(delta,forward);
    gl_Position = vec4(dot(delta,right)/projection.x,dot(delta,up)/projection.y,
        projection.z*z-0.15*(projection.z+1.0),z);
    p=position;
    n=normal;
    albedo=pow(color,vec3(2.2));
    surface=material;
}
)";
constexpr auto fragmentShader=R"(
#version 330 core
in vec3 p;
in vec3 n;
in vec3 albedo;
in vec2 surface;
uniform vec3 camera;
uniform vec3 forward;
uniform vec3 sun;
uniform vec3 sunlight;
uniform vec3 sky;
uniform vec3 ambientLevel;
uniform vec3 cascadeEnds;
uniform mat4 shadowVP[3];
uniform sampler2D shadow0;
uniform sampler2D shadow1;
uniform sampler2D shadow2;
out vec4 frag;
float depthAt(int cascade,vec2 uv) {
    if(cascade==0) return texture(shadow0,uv).r;
    if(cascade==1) return texture(shadow1,uv).r;
    return texture(shadow2,uv).r;
}
float visibility(int cascade,float nl) {
    vec3 uv=(shadowVP[cascade]*vec4(p,1)).xyz*.5+.5;
    if(any(lessThan(uv,vec3(.002))) || any(greaterThan(uv,vec3(.998)))) return 1.0;
    float lit=0.0;
    float bias=max(.00032,.0015*(1-nl));
    for(int y=-1;y<=1;++y) for(int x=-1;x<=1;++x)
        lit+=(uv.z-bias<=depthAt(cascade,uv.xy+vec2(x,y)/1024.0))?1.0:0.0;
    return lit/9.0;
}
float sunMask(float nl) {
    if(length(sunlight)<.01) return 1.0;
    float d=dot(p-camera,forward);
    if(d>cascadeEnds.z) return 1.0;
    int layer=d<cascadeEnds.x?0:d<cascadeEnds.y?1:2;
    float edge=layer==0?cascadeEnds.x:layer==1?cascadeEnds.y:cascadeEnds.z;
    float a=visibility(layer,nl);
    float blend=smoothstep(edge*.87,edge,d);
    if(blend<=0.0) return a;
    return mix(a,layer<2?visibility(layer+1,nl):1.0,blend);
}
const float pi=3.14159265;
float hash(vec2 uv) {
    return fract(sin(dot(uv,vec2(127.1,311.7)))*43758.5453);
}
float soil(vec2 uv) {
    vec2 p=floor(uv);
    vec2 f=fract(uv);
    f=f*f*(3.0-2.0*f);
    return mix(mix(hash(p),hash(p+vec2(1,0)),f.x),
               mix(hash(p+vec2(0,1)),hash(p+vec2(1,1)),f.x),f.y);
}

float smith(float nDot,float k) {
    return nDot/(nDot*(1.0-k)+k);
}

void main() {
    vec3 view=normalize(camera-p);
    vec3 N=faceforward(normalize(n),-view,normalize(n));
    vec3 light=normalize(sun);
    vec3 halfLight=normalize(light+view);
    float nl=max(dot(N,light),0.0);
    float nv=max(dot(N,view),0.001);
    float nh=max(dot(N,halfLight),0.0);
    float vh=max(dot(view,halfLight),0.0);
    float r=clamp(surface.x,0.09,1.0);
    float m=surface.y;
    float a2=r*r*r*r;
    float denom=nh*nh*(a2-1.0)+1.0;
    float d=a2/(pi*denom*denom);
    float k=(r+1.0)*(r+1.0)/8.0;
    vec3 color=albedo;
    if(r>0.91 && m==0.0) {
        float cover=soil(p.xz*.78);
        float gravel=mix(soil(p.xz*9.0),.5,smoothstep(12.0,38.0,length(camera-p)));
        float path=1.0-smoothstep(1.34,2.12,abs(p.x+sin(p.z*.115)*2.65)+(cover-.5)*.71);
        path*=1.0-smoothstep(15.0,24.0,p.z);
        vec3 grass=mix(vec3(.29,.39,.25),vec3(.43,.50,.31),cover);
        vec3 earth=mix(vec3(.54,.45,.32),vec3(.64,.55,.40),cover);
        color=pow(mix(grass,earth,path)*(0.91+.18*gravel),vec3(2.2));
    }
    vec3 f0=mix(vec3(0.04),color,m);
    vec3 f=f0+(1.0-f0)*pow(1.0-vh,5.0);
    vec3 spec=d*smith(nl,k)*smith(nv,k)*f/max(4.0*nl*nv,0.001);
    vec3 diffuse=(1.0-f)*(1.0-m)*color/pi;
    vec3 ambient=mix(vec3(0.28,0.31,0.27),vec3(0.54,0.63,0.70),0.5+0.5*N.y);
    vec3 lit=color*ambient*ambientLevel.x+(diffuse+spec)*sunlight*nl*sunMask(nl);
    lit=lit/(lit+vec3(1.0));
    lit=pow(lit,vec3(1.0/2.2));
    frag=vec4(mix(lit,sky,smoothstep(12.0,75.0,length(camera-p))),1.0);
}
)";

constexpr auto depthVertex=R"(
#version 330 core
layout(location=0) in vec3 position;
uniform mat4 lightProjection;
void main(){gl_Position=lightProjection*vec4(position,1);}
)";
constexpr auto depthFragment=R"(
#version 330 core
void main(){}
)";
constexpr auto particleVertex=R"(
#version 330 core
layout(location=0) in vec3 position;
layout(location=3) in vec2 material;
uniform vec3 camera,right,up,forward,projection;
out float opacity;
void main() {
    vec3 delta=position-camera;
    float z=dot(delta,forward);
    gl_Position=vec4(dot(delta,right)/projection.x,dot(delta,up)/projection.y,
        projection.z*z-0.15*(projection.z+1.0),z);
    gl_PointSize=clamp(material.x*850.0/max(z,.1),2,74);
    opacity=material.y;
}
)";
constexpr auto particleFragment=R"(
#version 330 core
in float opacity;
out vec4 frag;
uniform vec3 sky;
void main() {
    float edge=length(gl_PointCoord-.5)*2.0;
    frag=vec4(mix(sky,vec3(.82,.64,.41),.58),opacity*(1.0-smoothstep(.15,1.,edge))*.53);
}
)";

struct Video {
    SDL_Window* window{};
    SDL_GLContext context{};
    explicit Video(bool visible=false) {
        if(!SDL_Init(SDL_INIT_VIDEO)) throw std::runtime_error(SDL_GetError());
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,24);
        window=SDL_CreateWindow("Reif Engine GPU",width,height,SDL_WINDOW_OPENGL|(visible?0:SDL_WINDOW_HIDDEN));
        if(window) context=SDL_GL_CreateContext(window);
        if(!context) {
            const auto message=std::string(SDL_GetError());
            if(window) SDL_DestroyWindow(window);
            SDL_Quit();
            throw std::runtime_error("OpenGL 3.3: "+message);
        }
    }
    ~Video() { SDL_GL_DestroyContext(context); SDL_DestroyWindow(window); SDL_Quit(); }
    Video(const Video&)=delete;
    Video& operator=(const Video&)=delete;
};

struct Pipeline {
    GL& gl;
    GLuint program{},vao{},buffer{};
    explicit Pipeline(GL& api):gl(api) {}
    ~Pipeline() {
        if(buffer) gl.dropBuffer(1,&buffer);
        if(vao) gl.dropVao(1,&vao);
        if(program) gl.dropProgram(program);
    }
    void setup(const char* vertex=vertexShader,const char* fragment=fragmentShader) {
        const auto vs=compile(GL_VERTEX_SHADER,vertex);
        GLuint fs{};
        try { fs=compile(GL_FRAGMENT_SHADER,fragment); }
        catch(...) { gl.dropShader(vs); throw; }
        program=gl.createProgram();
        gl.attach(program,vs);
        gl.attach(program,fs);
        gl.link(program);
        gl.dropShader(vs);
        gl.dropShader(fs);
        GLint status{};
        gl.programStatus(program,GL_LINK_STATUS,&status);
        if(!status) {
            std::array<char,2048> log{};
            gl.programLog(program,GLsizei(log.size()),nullptr,log.data());
            throw std::runtime_error(std::string("PBR program: ")+log.data());
        }
        gl.genVao(1,&vao);
        gl.genBuffer(1,&buffer);
        gl.bindVao(vao);
        gl.bindBuffer(GL_ARRAY_BUFFER,buffer);
        gl.useProgram(program);
    }

    GLuint compile(GLenum type,const char* source) {
        const auto handle=gl.createShader(type);
        gl.source(handle,1,&source,nullptr);
        gl.compile(handle);
        GLint status{};
        gl.shaderStatus(handle,GL_COMPILE_STATUS,&status);
        if(!status) {
            std::array<char,2048> log{};
            gl.shaderLog(handle,GLsizei(log.size()),nullptr,log.data());
            gl.dropShader(handle);
            throw std::runtime_error(std::string("PBR shader: ")+log.data());
        }
        return handle;
    }
};

struct Camera {
    Vec eye{-1.55f,3.4f,5.65f};
    Vec forward=unit(Vec{-3.32f,.94f,-3.8f}-eye);
    Vec right=unit(cross(forward,{0,1,0}));
    Vec up=cross(right,forward);
    Camera()=default;
    Camera(Vec position,Vec focus):eye(position),forward(unit(focus-eye)),
        right(unit(cross(forward,{0,1,0}))),up(cross(right,forward)) {}

    bool visible(Vec point,float radius) const {
        const auto offset=point-eye;
        const auto z=dot(offset,forward);
        if(z+radius<nearPlane || z-radius>farPlane) return false;
        const auto x=std::abs(dot(offset,right)), y=std::abs(dot(offset,up));
        return x<=z*tanX+radius*std::sqrt(1+tanX*tanX) &&
               y<=z*tanY+radius*std::sqrt(1+tanY*tanY);
    }
};
struct Vertex {
    Vec position,normal,color;
    float roughness,metalness;
};
struct DrawList {
    std::vector<Vertex> vertices;
    int drawn=0,culled=0;
    std::vector<std::string> visibleNetwork;

    void add(const studio::Mesh& mesh,const Transform& model,float scale,float roughness,float metalness,
             const Camera& camera,bool culling=true) {
        if(mesh.faces.empty()) return;
        Vec lo=mesh.vertices.front(),hi=lo;
        for(const auto p:mesh.vertices) {
            lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
            hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
        }
        const auto center=model.position+model.rotation.apply((lo+hi)*(.5f*scale));
        const auto extent=hi-lo;
        const float radius=std::sqrt(dot(extent,extent))*.5f*scale;
        if(culling && !camera.visible(center,radius)) { ++culled; return; }
        ++drawn;
        auto point=[&](int i) { return model.position+model.rotation.apply(mesh.vertices[i]*scale); };
        for(const auto& face:mesh.faces) {
            const auto a=point(face.vertices[0]),b=point(face.vertices[1]),c=point(face.vertices[2]);
            const auto n=unit(cross(b-a,c-a));
            if(dot(n,n)==0) continue;
            const Vec color{face.color.r/255.f,face.color.g/255.f,face.color.b/255.f};
            for(const auto p:{a,b,c}) vertices.push_back({p,n,color,roughness,metalness});
        }
    }
};

DrawList gather(const World& world,const Camera& camera,const std::vector<ReplicaObject>* replicas,bool culling=true) {
    DrawList result;
    const auto& scene=world.scene();
    const auto& ecs=world.registry();
    if(const auto cells=world.stream()) {
        for(const auto& [coord,cell]:cells->active) {
            result.add(cell.ground,{},1.f,.92f,0.f,camera,culling);
            result.add(cell.scenery,{},1.f,.80f,0.f,camera,culling);
        }
    } else result.add(scene.terrain.mesh(),{},1.f,.92f,0.f,camera,culling);
    result.add(world.effects().cloth(),{},1.f,.82f,0.f,camera,culling);
    result.add(world.effects().water(),{},1.f,.23f,.12f,camera,culling);
    for(const auto id:ecs.entities()) {
        if(id==world.player() && !world.actorVisible()) continue;
        const auto& visual=ecs.renderables.at(id);
        if(!visual.visible) continue;
        const int index=visual.sceneIndex;
        const auto& transform=ecs.transforms.at(id);
        if(index<=-2) continue;
        if(index==-1) {
            result.add(boxMesh(ecs.bodies.at(id).half,ecs.renderables.at(id).color),
                       transform,1.f,.44f,.16f,camera,culling);
        } else {
            auto mesh=id==world.player()?scene.rig.mesh:scene.meshes[index];
            if(id==world.player()) mesh.vertices=world.characterVertices();
            const auto prior=result.vertices.size();
            result.add(mesh,transform,scene.entities[index].scale,.76f,.02f,camera,culling);
            if(culling && visual.replicatedAngles && prior!=result.vertices.size())
                result.visibleNetwork.push_back("studio/"+ecs.id(id));
        }
    }
    if(replicas) {
        for(const auto& object:*replicas) {
            const auto prior=result.vertices.size();
            const auto mesh=object.avatar?*object.avatar:boxMesh(object.halfExtents,object.color);
            auto scale=object.avatar?scene.entities[scene.actor].scale:1.f;
            result.add(mesh,object.transform,scale,.70f,0.f,camera,culling);
            if(result.vertices.size()!=prior && culling) result.visibleNetwork.push_back(object.id);
        }
    }
    return result;
}
struct DrawStats {
    int drawn,culled;
    std::size_t triangles,shadowTriangles,particles;
    std::vector<std::string> visibleNetwork;
};

void set(GL& gl,GLuint program,const char* name,Vec v) {
    gl.uniform3(gl.uniform(program,name),v.x,v.y,v.z);
}

void cameraUniforms(GL& gl,GLuint program,const Camera& camera) {
    set(gl,program,"camera",camera.eye);
    set(gl,program,"right",camera.right);
    set(gl,program,"up",camera.up);
    set(gl,program,"forward",camera.forward);
    set(gl,program,"projection",{tanX,tanY,(farPlane+nearPlane)/(farPlane-nearPlane)});
}

void submit(GL& gl,Pipeline& pipeline,const std::vector<Vertex>& vertices) {
    gl.useProgram(pipeline.program);
    gl.bindVao(pipeline.vao);
    gl.bindBuffer(GL_ARRAY_BUFFER,pipeline.buffer);
    gl.buffer(GL_ARRAY_BUFFER,GLsizeiptr(vertices.size()*sizeof(Vertex)),vertices.data(),GL_STREAM_DRAW);
    constexpr std::array<std::size_t,4> offsets{offsetof(Vertex,position),offsetof(Vertex,normal),
                                      offsetof(Vertex,color),offsetof(Vertex,roughness)};
    for(GLuint i=0;i<offsets.size();++i) {
        gl.attribute(i,i==3?2:3,GL_FLOAT,GL_FALSE,sizeof(Vertex),
                     reinterpret_cast<const void*>(offsets[i]));
        gl.enableAttribute(i);
    }
}

using Matrix=std::array<float,16>;
constexpr std::array<float,3> splits{13,31,66};

Matrix shadowMatrix(const Camera& camera,Vec sun,float start,float end) {
    // Ajusta o volume à fatia de câmera e fixa seu centro à grade do mapa.
    const Vec x=unit(cross({0,1,0},sun));
    const Vec y=cross(sun,x);
    const auto center=camera.eye+camera.forward*((start+end)*.5f);
    const auto slice=std::hypot(end*tanX,end*tanY);
    const float radius=std::ceil(std::hypot((end-start)*.5f,slice)+2);
    const float texel=2*radius/1024;
    const float centerX=std::round(dot(center,x)/texel)*texel;
    const float centerY=std::round(dot(center,y)/texel)*texel;
    const float centerZ=dot(center,sun);
    const float range=radius+48;
    return {x.x/radius,y.x/radius,-sun.x/range,0,
            x.y/radius,y.y/radius,-sun.y/range,0,
            x.z/radius,y.z/radius,-sun.z/range,0,
            -centerX/radius,-centerY/radius,centerZ/range,1};
}
struct FrameRenderer {
    GL& gl;
    Pipeline main,depth,dust;
    GLuint framebuffer{};
    std::array<GLuint,3> maps{};

    explicit FrameRenderer(GL& api):gl(api),main(api),depth(api),dust(api) {
        main.setup();
        depth.setup(depthVertex,depthFragment);
        dust.setup(particleVertex,particleFragment);
        gl.genFbo(1,&framebuffer);
        gl.genTextures(3,maps.data());
        for(const auto id:maps) {
            gl.texture(GL_TEXTURE_2D,id);
            gl.textureImage(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,1024,1024,0,GL_DEPTH_COMPONENT,GL_FLOAT,nullptr);
            gl.textureParameter(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
            gl.textureParameter(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
            gl.textureParameter(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            gl.textureParameter(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        }
    }
    ~FrameRenderer() { gl.dropTextures(3,maps.data()); gl.dropFbo(1,&framebuffer); }

    void attach(int cascade) {
        gl.bindFbo(GL_FRAMEBUFFER,framebuffer);
        gl.framebufferTexture(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,maps[cascade],0);
        gl.drawBuffer(GL_NONE);
        gl.readBuffer(GL_NONE);
        if(gl.framebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("incomplete CSM framebuffer");
    }

    Json coverage() {
        std::vector<float> pixels(1024*1024);
        Json result=Json::array();
        for(int i=0;i<3;++i) {
            attach(i);
            gl.read(0,0,1024,1024,GL_DEPTH_COMPONENT,GL_FLOAT,pixels.data());
            result.push_back(std::ranges::count_if(pixels,[](float depth){return depth<.999f;}));
        }
        gl.bindFbo(GL_FRAMEBUFFER,0);
        return result;
    }

    DrawStats draw(const World& world,const Camera& camera,const std::vector<ReplicaObject>* replicas=nullptr) {
        const auto& air=world.atmosphere();
        const auto sun=unit(air.light);
        const auto caster=gather(world,camera,replicas,false);
        const auto visible=gather(world,camera,replicas);
        gl.enable(GL_DEPTH_TEST);
        submit(gl,depth,caster.vertices);
        gl.viewport(0,0,1024,1024);
        std::array<Matrix,3> projections{};
        for(int i=0;i<3;++i) {
            attach(i);
            gl.clear(GL_DEPTH_BUFFER_BIT);
            projections[i]=shadowMatrix(camera,sun,i==0?nearPlane:splits[i-1],splits[i]);
            gl.uniformMatrix(gl.uniform(depth.program,"lightProjection"),1,GL_FALSE,projections[i].data());
            gl.draw(GL_TRIANGLES,0,GLsizei(caster.vertices.size()));
        }
        gl.bindFbo(GL_FRAMEBUFFER,0);

        submit(gl,main,visible.vertices);
        cameraUniforms(gl,main.program,camera);
        for(int i=0;i<3;++i) {
            gl.activeTexture(GL_TEXTURE0+i);
            gl.texture(GL_TEXTURE_2D,maps[i]);
            const auto sampler="shadow"+std::to_string(i);
            const auto matrix="shadowVP["+std::to_string(i)+"]";
            gl.uniformInt(gl.uniform(main.program,sampler.c_str()),i);
            gl.uniformMatrix(gl.uniform(main.program,matrix.c_str()),1,GL_FALSE,projections[i].data());
        }
        set(gl,main.program,"cascadeEnds",{splits[0],splits[1],splits[2]});
        set(gl,main.program,"sun",sun);
        set(gl,main.program,"sunlight",air.color);
        set(gl,main.program,"sky",air.sky);
        set(gl,main.program,"ambientLevel",{air.ambient,0,0});
        gl.viewport(0,0,width,height);
        gl.clearColor(air.sky.x,air.sky.y,air.sky.z,1);
        gl.clear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        gl.draw(GL_TRIANGLES,0,GLsizei(visible.vertices.size()));

        std::vector<Vertex> particles;
        for(const auto& p:world.particles().live())
            if(camera.visible(p.position,p.size))
                particles.push_back({p.position,{},{},p.size,p.remaining/p.lifetime});
        std::ranges::sort(particles,[&](const Vertex& a,const Vertex& b){
            return dot(a.position-camera.eye,camera.forward)>dot(b.position-camera.eye,camera.forward);
        });
        if(!particles.empty()) {
            submit(gl,dust,particles);
            cameraUniforms(gl,dust.program,camera);
            set(gl,dust.program,"sky",air.sky);
            gl.enable(GL_PROGRAM_POINT_SIZE);
            gl.enable(GL_BLEND);
            gl.blendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
            gl.depthMask(GL_FALSE);
            gl.draw(GL_POINTS,0,GLsizei(particles.size()));
            gl.depthMask(GL_TRUE);
            gl.disable(GL_BLEND);
        }
        return {visible.drawn,visible.culled,visible.vertices.size()/3,caster.vertices.size()/3,particles.size(),visible.visibleNetwork};
    }
};
}

void playGpu(World& world,MultiplayerClient* client) {
    Video video(true);
    GL gl;
    FrameRenderer renderer(gl);
    SDL_GL_SetSwapInterval(1);
    using Clock=std::chrono::steady_clock;
    auto before=Clock::now();
    double lag=0;
    float orbit=.28f;
    bool debug=false;
    unsigned int frames=0;
    auto networkUpdate=before;
    std::string feedback;
    auto status=[&](const Json& reply,const char* success) {
        feedback=reply.at("ok").get<bool>()?success:reply.value("error",std::string("falha de rede"));
    };
    SDL_SetWindowTitle(video.window,"Reif Engine GPU | WASD andar | Shift correr | mouse direito orbitar | Esc voltar");
    for(;;) {
        SDL_Event event;
        while(SDL_PollEvent(&event)) {
            if(event.type==SDL_EVENT_QUIT ||
               (event.type==SDL_EVENT_KEY_DOWN && event.key.scancode==SDL_SCANCODE_ESCAPE))
                return;
            if(event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                if(client) {
                    if(event.key.scancode==SDL_SCANCODE_E) {
                        if(client->snapshot().contains("studio")) {
                            const auto response=client->studioUseNearby();
                            feedback=response.value("event",response.value("error",std::string{}));
                        } else status(client->collectNearby(),"CAIXA COLETADA");
                    }
                    if(event.key.scancode==SDL_SCANCODE_F) status(client->fortify(),"BASE FORTIFICADA");
                    if(event.key.scancode==SDL_SCANCODE_F3) debug=!debug;
                    if(event.key.scancode==SDL_SCANCODE_T && client->snapshot().contains("quest")) {
                        const auto response=client->questNearby();
                        feedback=response.value("event",response.value("error",std::string{}));
                    }
                    if(client->snapshot().contains("survival")) {
                        if(event.key.scancode==SDL_SCANCODE_G) status(client->stash("deposit","supply"),"GUARDADO");
                        if(event.key.scancode==SDL_SCANCODE_H) status(client->stash("withdraw","supply"),"RETIRADO");
                        if(event.key.scancode==SDL_SCANCODE_Q) status(client->consume("food"),"COMEU");
                        if(event.key.scancode==SDL_SCANCODE_C) status(client->consume("water"),"BEBEU");
                        if(event.key.scancode==SDL_SCANCODE_R) status(client->respawn(),"RESPAWN");
                    }
                } else {
                    if(event.key.scancode==SDL_SCANCODE_F3) {
                        debug=!debug;
                        if(!debug) SDL_SetWindowTitle(video.window,"Reif Engine GPU | F3 Debug | F6 FX | F7 Ragdoll | F8 Face");
                    }
                    if(event.key.scancode==SDL_SCANCODE_F6) world.placeEffects();
                    if(event.key.scancode==SDL_SCANCODE_F7) world.toggleRagdoll({.4f,0,1.f});
                    if(event.key.scancode==SDL_SCANCODE_F8) world.setFace({{"smile",1},{"jaw",.4f}});
                }
            }
            if(event.type==SDL_EVENT_MOUSE_MOTION && (event.motion.state&SDL_BUTTON_RMASK))
                orbit-=event.motion.xrel*.009f;
        }
        const auto now=Clock::now();
        lag=std::min(.10,lag+std::chrono::duration<double>(now-before).count());
        before=now;
        const auto* keys=SDL_GetKeyboardState(nullptr);
        const Vec back{std::sin(orbit),0,std::cos(orbit)};
        const Vec lateral{back.z,0,-back.x};
        const Vec motion=lateral*(int(keys[SDL_SCANCODE_D])-int(keys[SDL_SCANCODE_A]))+
            back*(int(keys[SDL_SCANCODE_S])-int(keys[SDL_SCANCODE_W]));
        const float speed=(keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT])?5.4f:3.f;
        if(client) {
            if(now>=networkUpdate) {
                networkUpdate=now+std::chrono::milliseconds(50);
                const auto response=client->input(unit(motion),speed>4);
                if(!response.at("ok").get<bool>())
                    throw std::runtime_error(response.value("error",std::string("input rejected")));
                const auto& state=client->snapshot();
                const auto& own=state.at("players").at(client->player());
                const auto supply=own.at("inventory").value("supply",0);
                const auto base=state.at("bases").at("camp").at("level").get<int>();
                const auto players=state.at("multiplayer").at("online").size();
                auto title="Reif Multiplayer | "+client->player()+" | "+std::to_string(players)+
                    "/2 | suprimentos "+std::to_string(supply)+" | base "+std::to_string(base)+
                    (state.contains("studio")?" | E interagir":" | E coletar, F fortificar")+(feedback.empty()?"":" | "+feedback)+
                    (debug?" | tick "+state.at("multiplayer").at("tick").dump():"");
                if(state.contains("quest")) {
                    const auto& progress=state.at("quest").at("players").at(client->player());
                    title += " | T interagir | "+progress.at("quest_state").get<std::string>()+
                        " "+std::to_string(progress.at("defeated").size())+"/"+
                        std::to_string(state.at("quest").at("targets").size());
                }
                if(state.contains("survival"))
                    title += " | HP "+own.at("health").dump()+" | comida "+own.at("hunger").dump()+
                        " | agua "+own.at("thirst").dump()+" | G/H stash, Q/C consumir, R respawn";
                SDL_SetWindowTitle(video.window,title.c_str());
            }
        } else {
            while(lag>=World::timestep) {
                world.step(unit(motion)*speed);
                lag-=World::timestep;
            }
        }
        const auto& player=world.registry().transforms.at(world.player()).position;
        const auto focus=player+Vec{0,1.05f,0};
        const auto stats=renderer.draw(world,Camera{focus+back*5.6f+Vec{0,2.2f,0},focus},client?&client->objects():nullptr);
        if(!client && debug && ++frames%10==1) {
            const auto profile=world.profile().inspect();
            const auto title="Reif Debug | tick "+std::to_string(profile.at("ticks").get<std::uint64_t>())
                +" | cells "+std::to_string(world.stream()?world.stream()->active.size():0)
                +" | triangles "+std::to_string(stats.triangles)
                +" | Jolt "+std::to_string(profile.at("physics").at("lastMs").get<double>())+" ms"
                +" | ragdoll "+(world.effects().ragdollActive()?"on":"off");
            SDL_SetWindowTitle(video.window,title.c_str());
        }
        if(!SDL_GL_SwapWindow(video.window)) throw std::runtime_error(SDL_GetError());
        SDL_Delay(1);
    }
}

Json benchmarkGpu(World& world,int frames,int warmup) {
    if(frames<8 || frames>1800 || warmup<2 || warmup>600)
        throw std::runtime_error("benchmark requires 8..1800 measured frames and 2..600 warm-up frames");
    Video video;
    GL gl;
    FrameRenderer renderer(gl);
    const bool uncapped=SDL_GL_SetSwapInterval(0);
    // SDL returns the actual interval through an output parameter.
    int interval=-1;
    const bool vsyncOff=uncapped && SDL_GL_GetSwapInterval(&interval) && interval==0;
    auto deviceString=[&](GLenum key) {
        const auto* value=reinterpret_cast<const char*>(gl.getString(key));
        return std::string(value?value:"unknown");
    };
    const auto vendor=deviceString(GL_VENDOR), device=deviceString(GL_RENDERER), version=deviceString(GL_VERSION);
    auto identity=vendor+" "+device;
    std::ranges::transform(identity,identity.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
    auto includes=[&](std::string_view term){return identity.find(term)!=std::string::npos;};
    const bool software=includes("llvmpipe") || includes("softpipe") || includes("swiftshader") ||
        includes("software") || includes("lavapipe") || includes("warp") || includes("gdi generic") ||
        includes("swrast") || includes("basic render") || includes("virgl") || includes("virtual") ||
        includes("vmware") || includes("parallels") || includes("angle");
    const bool recognized=!software && (includes("nvidia") || includes("geforce") || includes("radeon") ||
        includes("amd") || includes("intel"));
    GLint bits=0;
    gl.queryInfo(GL_TIMESTAMP,GL_QUERY_COUNTER_BITS,&bits);
    std::vector<GLuint> queries(bits>0?2*frames:0);
    if(!queries.empty()) gl.genQueries(GLsizei(queries.size()),queries.data());

    using Clock=std::chrono::steady_clock;
    auto ms=[](auto duration){return std::chrono::duration<double,std::milli>(duration).count();};
    std::vector<double> simulation,submit,frameTime,gpu;
    std::size_t totalTriangles=0;
    auto frame=[&](int counter,bool measure) {
        const auto start=Clock::now();
        const float angle=counter*.0104719755f;
        world.step({0,0,3.0f});
        const auto afterSimulation=Clock::now();
        const auto focus=world.registry().transforms.at(world.player()).position+Vec{0,1,0};
        const Camera camera{focus+Vec{6*std::sin(angle),2.5f,6*std::cos(angle)},focus};
        if(measure && !queries.empty()) gl.queryTimestamp(queries[2*counter],GL_TIMESTAMP);
        const auto stats=renderer.draw(world,camera);
        if(measure && !queries.empty()) gl.queryTimestamp(queries[2*counter+1],GL_TIMESTAMP);
        const auto afterSubmit=Clock::now();
        if(!SDL_GL_SwapWindow(video.window)) throw std::runtime_error(SDL_GetError());
        if(measure) {
            simulation.push_back(ms(afterSimulation-start));
            submit.push_back(ms(afterSubmit-afterSimulation));
            frameTime.push_back(ms(Clock::now()-start));
            totalTriangles+=stats.triangles;
        }
    };
    for(int i=0;i<warmup;++i) frame(i,false);
    auto finish=bind<decltype(&glFinish)>("glFinish");
    finish();
    const auto start=Clock::now();
    for(int i=0;i<frames;++i) frame(i,true);
    finish();
    const auto elapsed=ms(Clock::now()-start);
    if(!queries.empty()) {
        for(int i=0;i<frames;++i) {
            GLuint64 begin=0,end=0;
            gl.queryResult(queries[2*i],GL_QUERY_RESULT,&begin);
            gl.queryResult(queries[2*i+1],GL_QUERY_RESULT,&end);
            if(begin && end>begin) gpu.push_back((end-begin)/1.0e6);
        }
        gl.dropQueries(GLsizei(queries.size()),queries.data());
    }
    if(gl.getError()!=GL_NO_ERROR) throw std::runtime_error("OpenGL benchmark failed");
    auto profile=[](std::vector<double>& samples)->Json {
        if(samples.empty()) return nullptr;
        std::ranges::sort(samples);
        const auto p95=samples[std::size_t(std::ceil(samples.size()*.95))-1];
        return {{"samples",samples.size()},{"meanMs",std::accumulate(samples.begin(),samples.end(),0.0)/samples.size()},
                {"p95Ms",p95},{"maxMs",samples.back()}};
    };
    const auto fps=1000*frames/elapsed;
    const auto gpuProfile=profile(gpu), frameProfile=profile(frameTime);
    const bool accepted=recognized && vsyncOff && gpu.size()==std::size_t(frames) &&
        frames>=600 && warmup>=60 && fps>=60 && frameProfile.at("p95Ms")<=1000.0/60.0 &&
        gpuProfile.at("p95Ms")<=1000.0/60.0;
    return {{"ok",true},{"schemaVersion",1},{"engineVersion",REIF_WORLD_VERSION},
            {"api","OpenGL"},{"resolution",{width,height}},{"vendor",vendor},{"renderer",device},{"driver",version},
            {"softwareRenderer",software},{"recognizedHardwareRenderer",recognized},{"vsyncDisabled",vsyncOff},
            {"frames",frames},{"warmupFrames",warmup},{"elapsedMs",elapsed},{"averageFps",fps},
            {"averageTriangles",totalTriangles/double(frames)},{"cpuSimulation",profile(simulation)},
            {"cpuSubmit",profile(submit)},{"frameWall",frameProfile},{"gpuTimestamps",gpuProfile},
            {"acceptance60Fps",accepted}};
}

Json renderGpuFrame(const World& world,const fs::path& output,const std::vector<ReplicaObject>* replicas) {
    Video window;
    GL gl;
    FrameRenderer renderer(gl);
    const auto focus=world.registry().transforms.at(world.player()).position+Vec{0,.9f,0};
    const auto camera=replicas?Camera{focus+Vec{1.7f,2.7f,6.f},focus+Vec{.65f,-.20f,-1.35f}}:
        world.stream()?Camera{focus+Vec{3.75f,2.25f,5.75f},focus}:Camera{};
    GLint counterBits=0;
    gl.queryInfo(GL_TIMESTAMP,GL_QUERY_COUNTER_BITS,&counterBits);
    std::array<GLuint,2> query{};
    if(counterBits>0) {
        gl.genQueries(2,query.data());
        gl.queryTimestamp(query[0],GL_TIMESTAMP);
    }
    const auto cpuStart=std::chrono::steady_clock::now();
    const auto batch=renderer.draw(world,camera,replicas);
    const auto cpuMs=std::chrono::duration<double,std::milli>(
        std::chrono::steady_clock::now()-cpuStart).count();
    Json gpuMs=nullptr;
    if(query[0]) {
        gl.queryTimestamp(query[1],GL_TIMESTAMP);
        GLuint64 start=0,end=0;
        gl.queryResult(query[0],GL_QUERY_RESULT,&start);
        gl.queryResult(query[1],GL_QUERY_RESULT,&end);
        gl.dropQueries(2,query.data());
        if(start && end>=start) gpuMs=(end-start)/1.0e6;
    }
    std::vector<unsigned char> pixels(width*height*4);
    gl.read(0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    if(gl.getError()!=GL_NO_ERROR) throw std::runtime_error("OpenGL render/readback failed");
    for(int y=0;y<height/2;++y)
        std::swap_ranges(pixels.data()+y*width*4,pixels.data()+(y+1)*width*4,
                         pixels.data()+(height-1-y)*width*4);
    auto frame=std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)>(
        SDL_CreateSurfaceFrom(width,height,SDL_PIXELFORMAT_RGBA32,pixels.data(),width*4),
        SDL_DestroySurface);
    if(!frame || !SDL_SaveBMP(frame.get(),output.string().c_str()))
        throw std::runtime_error(SDL_GetError());
    const auto* device=reinterpret_cast<const char*>(gl.getString(GL_RENDERER));
    return {{"ok",true},{"backend","gpu"},{"api","OpenGL 3.3"},
            {"device",device?device:"unknown"},{"drawn",batch.drawn},{"culled",batch.culled},
            {"triangles",batch.triangles},{"shadowTriangles",batch.shadowTriangles},
            {"visibleNetwork",batch.visibleNetwork},{"localAvatarDrawn",world.actorVisible()},{"cascades",3},{"shadowCoverage",renderer.coverage()},{"visibleParticles",batch.particles},
            {"hour",world.atmosphere().hour},{"file",output.string()},
            {"profile",{{"cpuSubmitMs",cpuMs},{"gpuElapsedMs",gpuMs},{"simulation",world.profile().inspect()}}}};
}
} // namespace ri

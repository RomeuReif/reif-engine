#include "graphics.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <SDL3/SDL_opengl_glext.h>

#include <algorithm>
#include <array>
#include <chrono>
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
out vec4 frag;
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
    vec3 light=normalize(vec3(-0.65,0.86,0.38));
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
    vec3 lit=color*ambient+(diffuse+spec)*vec3(3.7,3.1,2.6)*nl;
    lit=lit/(lit+vec3(1.0));
    lit=pow(lit,vec3(1.0/2.2));
    frag=vec4(mix(lit,vec3(0.53,0.66,0.70),smoothstep(12.0,75.0,length(camera-p))),1.0);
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
    void setup() {
        const auto vs=compile(GL_VERTEX_SHADER,vertexShader);
        GLuint fs{};
        try { fs=compile(GL_FRAGMENT_SHADER,fragmentShader); }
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

    void add(const studio::Mesh& mesh,const Transform& model,float scale,float roughness,float metalness,
             const Camera& camera) {
        if(mesh.faces.empty()) return;
        Vec lo=mesh.vertices.front(),hi=lo;
        for(const auto p:mesh.vertices) {
            lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
            hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
        }
        const auto center=model.position+model.rotation.apply((lo+hi)*(.5f*scale));
        const auto extent=hi-lo;
        const float radius=std::sqrt(dot(extent,extent))*.5f*scale;
        if(!camera.visible(center,radius)) { ++culled; return; }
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

DrawList gather(const World& world,const Camera& camera) {
    DrawList result;
    const auto& scene=world.scene();
    const auto& ecs=world.registry();
    result.add(scene.terrain.mesh(),{},1.f,.92f,0.f,camera);
    for(const auto id:ecs.entities()) {
        const int index=ecs.renderables.at(id).sceneIndex;
        const auto& transform=ecs.transforms.at(id);
        if(index==-2) continue;
        if(index==-1) {
            result.add(boxMesh(ecs.bodies.at(id).half,ecs.renderables.at(id).color),
                       transform,1.f,.44f,.16f,camera);
        } else {
            auto mesh=id==world.player()?scene.rig.mesh:scene.meshes[index];
            if(id==world.player()) mesh.vertices=studio::skin(scene.rig,scene.pose).vertices;
            result.add(mesh,transform,scene.entities[index].scale,.76f,.02f,camera);
        }
    }
    return result;
}
struct DrawStats { int drawn,culled; std::size_t triangles; };

DrawStats drawWorld(GL& gl,Pipeline& pipeline,const World& world,const Camera& camera) {
    const auto batch=gather(world,camera);
    auto set=[&](const char* key,Vec v) {
        gl.uniform3(gl.uniform(pipeline.program,key),v.x,v.y,v.z);
    };
    set("camera",camera.eye);
    set("right",camera.right);
    set("up",camera.up);
    set("forward",camera.forward);
    set("projection",{tanX,tanY,(farPlane+nearPlane)/(farPlane-nearPlane)});
    gl.buffer(GL_ARRAY_BUFFER,GLsizeiptr(batch.vertices.size()*sizeof(Vertex)),
              batch.vertices.data(),GL_STREAM_DRAW);
    constexpr std::array<std::size_t,4> offsets={offsetof(Vertex,position),offsetof(Vertex,normal),
                                      offsetof(Vertex,color),offsetof(Vertex,roughness)};
    for(GLuint i=0;i<offsets.size();++i) {
        gl.attribute(i,i==3?2:3,GL_FLOAT,GL_FALSE,sizeof(Vertex),
                     reinterpret_cast<const void*>(offsets[i]));
        gl.enableAttribute(i);
    }
    gl.viewport(0,0,width,height);
    gl.enable(GL_DEPTH_TEST);
    gl.clearColor(.53f,.66f,.70f,1);
    gl.clear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    gl.draw(GL_TRIANGLES,0,GLsizei(batch.vertices.size()));
    return {batch.drawn,batch.culled,batch.vertices.size()/3};
}
}

void playGpu(World& world) {
    Video video(true);
    GL gl;
    Pipeline pipeline(gl);
    pipeline.setup();
    SDL_GL_SetSwapInterval(1);
    using Clock=std::chrono::steady_clock;
    auto before=Clock::now();
    double lag=0;
    float orbit=.28f;
    SDL_SetWindowTitle(video.window,"Reif Engine GPU | WASD andar | Shift correr | mouse direito orbitar | Esc voltar");
    for(;;) {
        SDL_Event event;
        while(SDL_PollEvent(&event)) {
            if(event.type==SDL_EVENT_QUIT ||
               (event.type==SDL_EVENT_KEY_DOWN && event.key.scancode==SDL_SCANCODE_ESCAPE))
                return;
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
        while(lag>=World::timestep) {
            world.step(unit(motion)*speed);
            lag-=World::timestep;
        }
        const auto& player=world.registry().transforms.at(world.player()).position;
        const auto focus=player+Vec{0,1.05f,0};
        drawWorld(gl,pipeline,world,Camera{focus+back*5.6f+Vec{0,2.2f,0},focus});
        if(!SDL_GL_SwapWindow(video.window)) throw std::runtime_error(SDL_GetError());
        SDL_Delay(1);
    }
}

Json renderGpuFrame(const World& world,const fs::path& output) {
    Video window;
    GL gl;
    Pipeline pipeline(gl);
    pipeline.setup();
    const auto batch=drawWorld(gl,pipeline,world,Camera{});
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
            {"triangles",batch.triangles},{"file",output.string()}};
}
} // namespace ri

import { useEffect, useRef, useState, type CSSProperties } from 'react'

import processorUrl from "./audioWorklet.ts?worker&url";
import type { CXXConsole } from './emscripten/AMSEL';


export function GlCanvas({emuObject, moodLighting} : {emuObject : CXXConsole, moodLighting: boolean}) {
    const emuCanvas = useRef<HTMLCanvasElement>(null);
    const backgroundCanvas = useRef<HTMLCanvasElement>(null);
    const [actx, setActx] = useState(new AudioContext({sampleRate: 20000}));

    // const [aspect, setAspect] = useState(1)
    const [anode, setAnode] = useState<{audioNode: AudioWorkletNode | null}>({audioNode: null});
    const [touchPressed, setTouchPressed] = useState<boolean>(false);

    // const [margin, setMargin] = useState("");

    // window.addEventListener("resize", () => {
    //     if(window.innerHeight > window.innerWidth){
    //         setMargin("mb-80");
    //     }
    //     else{
    //         setMargin("");
    //     }
    // });

    const vertexCode = `#version 300 es
        in vec3 aPos;
        in vec2 aTex;
        out vec2 TexCoord;
        void main(){
            TexCoord = aTex;
            gl_Position = vec4(aPos, 1.0);
        }`
    const fragmentCode = `#version 300 es
      uniform sampler2D screenTexture;
      in highp vec2 TexCoord;
      out highp vec4 FragColor;
      void main(){
          FragColor = texture(screenTexture, TexCoord);
      }`

    // Setup
    useEffect(() => {
        let animationFrame = 0;
        let vbos : WebGLBuffer[] = [];
        const cur = emuCanvas.current!;
        const gl = cur.getContext("webgl2", {preserveDrawingBuffer: true})!;
        if(!gl) return;

        // if(emuObject){
        //     const sc = emuObject.getScreenConfig();
        //     const ratio = (emuObject.getX() * sc.totalWidthMul) / (emuObject.getY() * sc.totalHeightMul);
        //     setAspect(ratio);
        // }

        gl.clearColor(0,0,0,1);
        gl.clear(gl.COLOR_BUFFER_BIT);

        const program = gl.createProgram();

        const vertex = gl.createShader(gl.VERTEX_SHADER)!;
        const fragment = gl.createShader(gl.FRAGMENT_SHADER)!;
        gl.shaderSource(vertex, vertexCode);
        gl.shaderSource(fragment, fragmentCode);

        [vertex, fragment].forEach(shader => {
            gl.compileShader(shader);
            if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) {
                const info = gl.getShaderInfoLog(shader);
                throw new Error(`Could not compile WebGL program. \n\n${info}`);
            }
        });

        gl.attachShader(program, vertex!);
        gl.attachShader(program, fragment!);

        gl.linkProgram(program);

        if (!gl.getProgramParameter(program, gl.LINK_STATUS)) {
          const info = gl.getProgramInfoLog(program);
          throw new Error(`Could not compile WebGL program. \n\n${info}`);
        }

        gl.useProgram(program);

        const apos = gl.getAttribLocation(program, "aPos");
        const atex = gl.getAttribLocation(program, "aTex");

        if(emuObject){
            const sc = emuObject.getScreenConfig();
            for(const vbo of vbos){
                gl.deleteBuffer(vbo);
            }
            vbos = [];

            const x = emuObject.getX() * sc.totalWidthMul;
            const y = emuObject.getY() * sc.totalHeightMul;
            for(let i = 0; i < sc.screens.size(); i++){
                const screen = sc.screens.get(i)!;
                const vboPos = gl.createBuffer();
                vbos.push(vboPos);
                gl.bindBuffer(gl.ARRAY_BUFFER, vboPos);
    
                const left = screen.xOffset;
                const top = screen.yOffset;
                const right = left + emuObject.getX() * screen.scaling;
                const bottom = top + emuObject.getY() * screen.scaling;
    
                // [-1, +1]
                const x0 = (left / x) * 2 - 1;
                const x1 = (right / x) * 2 - 1;
                const y0 = 1 - (top / y) * 2;
                const y1 = 1 - (bottom / y) * 2;
    
                const quadPos = new Float32Array(
                [
                    x0,y1,1.0,
                    x0,y0,1.0,
                    x1,y1,1.0,
                    x1,y0,1.0
                ]);
                
                gl.bufferData(gl.ARRAY_BUFFER, quadPos, gl.STATIC_DRAW);
            }
        }
        

        const ebo = gl.createBuffer();
        gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, ebo);
        
        const quadIndices = new Int32Array(
            [
                0,1,2,3,2,1
            ]);
            
        gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, quadIndices, gl.STATIC_DRAW);

        const vboTex = gl.createBuffer();
        gl.bindBuffer(gl.ARRAY_BUFFER, vboTex);
        
        const quadTex = new Float32Array(
            [
                0,1,
                0,0,
                1,1,
                1,0
            ]);
            
        gl.bufferData(gl.ARRAY_BUFFER, quadTex, gl.STATIC_DRAW);
        
        gl.enableVertexAttribArray(apos);

        gl.enableVertexAttribArray(atex);

        gl.bindBuffer(gl.ARRAY_BUFFER, vboTex);

        gl.vertexAttribPointer(atex, 2, gl.FLOAT, false, 0, 0);

        const texture = gl.createTexture();
        gl.bindTexture(gl.TEXTURE_2D, texture);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);

        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 2, 2, 0, gl.RGBA, gl.UNSIGNED_BYTE,
                new Uint8Array([0, 0, 1, 1,   1, 0, 0, 1,     0, 1, 0, 1,     1, 1, 1, 1]));

        gl.viewport(0, 0, gl.canvas.width, gl.canvas.height);

        if(emuObject){
            let queueSize = 0;
            // Reset
            if(anode.audioNode){
                actx.close().then(() => {setActx(new AudioContext({sampleRate: 20000}))});
                setAnode({audioNode: null});
            }
            if(actx.state == "closed"){ return;}
            actx.audioWorklet.addModule(processorUrl).then(() => {
          
            anode.audioNode = new AudioWorkletNode(
              actx,
              "audioWorklet",
              {outputChannelCount: [2]}
            );
    
      
            anode.audioNode.port.onmessage = e => {
                if(emuObject && anode.audioNode && gl){
                    queueSize = e.data;
                    const q0 = [];
                    const q1 = [];
                    while(queueSize < 1024){
                        emuObject.clockUntilSampleReady();
                        const sample = emuObject.getSample();
                        q0.push(sample.first);
                        q1.push(sample.second);
                        queueSize += 1;
                    }
                    anode.audioNode?.port.postMessage({left: q0, right: q1});
                }
            };
          
            anode.audioNode?.connect(actx.destination);
    
            
            actx.resume();

            function render () {
                
                if(emuObject){
    
                    gl.bindTexture(gl.TEXTURE_2D, texture);
                    let i = 0;
                    gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
                    for(const vbo of vbos){
                        gl.bindBuffer(gl.ARRAY_BUFFER, vbo);
                        gl.vertexAttribPointer(apos, 3, gl.FLOAT, false, 0, 0);
                        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, emuObject.getX(), emuObject.getY(), 0, gl.RGBA, gl.UNSIGNED_BYTE,
                            emuObject.accessFramebufferJSI(i));
                        i++;
                        gl.drawElements(gl.TRIANGLES, 6, gl.UNSIGNED_INT, 0);
                    }
                    animationFrame = requestAnimationFrame(render);

                    if(backgroundCanvas.current){
                        const cur = backgroundCanvas.current!;
                        cur.width = emuCanvas.current!.width;
                        cur.height = emuCanvas.current!.height;
                        const gl2 = cur.getContext("2d")!;
                        gl2.drawImage(emuCanvas.current!, 0, 0);
                    }
                }
            }
    
            animationFrame = requestAnimationFrame(render);
    
            });
        }

        
        return () => {cancelAnimationFrame(animationFrame);}
    }, [emuObject, fragmentCode, vertexCode, actx, anode]);

    function getHeight(){
        if(emuObject){
            const sc = emuObject.getScreenConfig();
            return emuObject.getY() * sc.totalHeightMul;
        }
        else return 1;
    }
    function getWidth(){
        if(emuObject){
            const sc = emuObject.getScreenConfig();
            return emuObject.getX() * sc.totalWidthMul;
        }
        else return 1;
    }

    let left = 0;
    let width = 0;
    let top = 0;
    let height = 0;
    let aspectW = 1;
    let aspectH = 1;

    if(emuObject){
        const sc = emuObject.getScreenConfig();
        const x = emuObject.getX() * sc.totalWidthMul;
        aspectW = x;
        const y = emuObject.getY() * sc.totalHeightMul;
        aspectH = y;
        const t = emuObject.getTouchArea();
        if(t){
            const screen = sc.screens.get(t.screenIndex)!;
    
            left = ((screen.xOffset + t.screenPosition.left) * screen.scaling) / x;
            top = ((screen.yOffset + t.screenPosition.top) * screen.scaling) / y;
            width = ((t.screenPosition.right - t.screenPosition.left) * screen.scaling) / x;
            height = ((t.screenPosition.bottom - t.screenPosition.top) * screen.scaling) / y;
        }
        sc.screens.delete();
    }


    const touchScreenStyle : CSSProperties = {
        cursor:'crosshair',
        position:'absolute',
        objectFit:'contain',
        touchAction:'none',
        zIndex:'10',
        left:`${left*100}%`,
        width:`${width*100}%`,
        top:`${top*100}%`,
        height:`${height*100}%`
    }

    const style : CSSProperties = {
      maxWidth: "100%",
      position: 'relative',
      alignItems:'center',
      containerType:'size'
    }

    function maybeRenderMoody(){
        if(moodLighting){
            return (
                <div className='hidden dark:block brightness-100 mask-x-to-170% mask-y-to-170% grow fixed top-0 left-0' style={{zIndex: 0, pointerEvents: 'none'}}>
                    <canvas ref={backgroundCanvas} width={getWidth()} style={{imageRendering: 'smooth'}} height={getHeight()} className="h-screen w-screen flex grow blur-3xl" ></canvas>
                </div>
            )
        }
        else{
            return (<span></span>)
        }
    }

    function pressTouch(e : React.PointerEvent<HTMLDivElement>){
        const rect : DOMRect = e.currentTarget.getBoundingClientRect();
        const xOffset = e.clientX - rect.left;
        const yOffset = e.clientY - rect.top;
        const xf = xOffset / rect.width;
        const yf = yOffset / rect.height;
        if(emuObject){
            const sx = emuObject.getX();
            const sy = emuObject.getY();
            emuObject.setTouch(xf * sx, yf * sy);
            setTouchPressed(true);
        }
    }

    function releaseTouch(){
        setTouchPressed(false);
        if(emuObject){
            emuObject.releaseTouch();
        }
    }

    return (
        <div style={style} className={'flex grow justify-center'}>
            <div style={{
                position: "relative",
                width: `min(100cqw, calc(100cqh * ${aspectW / aspectH}))`,
                aspectRatio: `${aspectW / aspectH}`,
                zIndex:'1'
            }}>
                <canvas ref={emuCanvas} width={getWidth()} height={getHeight()} style={{imageRendering: 'pixelated', overflow: 'hidden', width: "100%", height:"100%", display:"block"}} >
                </canvas>
                <div style={touchScreenStyle}
                    onPointerDown={(e) => {pressTouch(e)}} onPointerMove={(e) => {if(touchPressed) pressTouch(e)}} onPointerUp={() => {releaseTouch()}} 
                ></div>
            </div>
            {maybeRenderMoody()}
        </div>


    )
}
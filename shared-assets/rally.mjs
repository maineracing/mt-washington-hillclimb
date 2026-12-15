// Original low-poly props in metres. +X follows the route, +Y is the driver's right.
// Faces are counterclockwise from the outside in a right-handed coordinate frame.
const chalk='F5F2DD', ink='192631', steel='89969D', orange='FF6219', red='D62D2D';
const yellow='FFD337', green='108856', blue='1668B4', dark='111721';
const add=(a,b)=>a.map((v,i)=>v+b[i]);
const mul=(a,n)=>a.map(v=>v*n);
const sub=(a,b)=>add(a,mul(b,-1));
const cross=([x,y,z],[a,b,c])=>[y*c-z*b,z*a-x*c,x*b-y*a];
const unit=a=>mul(a,1/Math.hypot(...a));
const circle=(count,point)=>Array.from({length:count},(_,i)=>point(2*Math.PI*i/count,i));

export function buildRallyProps() {
  const props={};
  let model;
  function start(id,collision) {
    model=props['rally.'+id]={faces:[]};
    if (collision) model.collision=collision;
  }
  // One flat color per face. Store integer millimetres for a compact portable file.
  function face(color,...points) {
    model.faces.push([color,...points.flat().map(x=>Math.round(x*1000))]);
  }
  function join(a,b,color) {
    for (let i=0;i<a.length;i++) {
      const j=(i+1)%a.length;
      face(color,a[i],a[j],b[j],b[i]);
    }
  }
  function cap(points,color) {
    for (let i=2;i<points.length;i++) face(color,points[0],points[i-1],points[i]);
  }
  function solid(a,b,color) {
    join(a,b,color);
    cap([...a].reverse(),color);
    cap(b,color);
  }
  function box(x,y,z,w,d,h,color) {
    const layer=t=>[[-1,-1],[1,-1],[1,1],[-1,1]].map(([i,j])=>[x+i*w/2,y+j*d/2,z+t*h/2]);
    solid(layer(-1),layer(1),color);
  }
  function beam(a,b,width,depth,color) {
    const axis=unit(sub(b,a)), u=unit(cross(axis,Math.abs(axis[0])<.9?[1,0,0]:[0,1,0]));
    const v=cross(axis,u);
    const layer=p=>[[-1,-1],[1,-1],[1,1],[-1,1]].map(([i,j])=>add(p,add(mul(u,i*width/2),mul(v,j*depth/2))));
    solid(layer(a),layer(b),color);
  }
  function tube(a,b,r,s,color,n=8) {
    const axis=unit(sub(b,a)), u=unit(cross(axis,Math.abs(axis[2])<.9?[0,0,1]:[1,0,0]));
    const v=cross(axis,u);
    const layer=(p,size)=>circle(n,t=>add(p,add(mul(u,size*Math.cos(t)),mul(v,size*Math.sin(t)))));
    solid(layer(a,r),layer(b,s),color);
  }
  function profile(x,y,levels,color,n=10) {
    const rings=levels.map(([z,a,b=a])=>circle(n,t=>[x+a*Math.cos(t),y+b*Math.sin(t),z]));
    for (let i=1;i<rings.length;i++) join(rings[i-1],rings[i],color);
    cap([...rings[0]].reverse(),color);
    cap(rings.at(-1),color);
  }
  function post() {
    box(.06,0,.82,.08,.08,1.8,steel);
    box(.06,0,.28,.085,.085,.22,ink);
    box(.06,0,.49,.085,.085,.15,orange);
  }
  for (const side of [-1,1]) {
    start(side<0?'chevron-left':'chevron-right');
    post();
    box(0,0,1.46,.065,1.28,.9,chalk);
    box(-.036,0,1.46,.015,1.22,.84,ink);
    for (const y of [-.28,.28]) for(const z of [-1,1])
      beam([-.055,side*(y-.15),1.46+z*.335],[-.055,side*(y+.155),1.46],.16,.02,yellow);
  }
  for (const jump of [false,true]) {
    start(jump?'jump':'warning');
    post();
    function triangle(x,s,color) {
      face(color,[x,-s*.61,1.46-s*.36],[x,0,1.46+s*.72],[x,s*.61,1.46-s*.36]);
    }
    triangle(-.005,1,red);
    triangle(-.01,.76,chalk);
    face(steel,[0,.61,1.1],[0,0,2.18],[0,-.61,1.1]);
    if (jump) {
      face(ink,[-.02,-.29,1.26],[-.02,-.12,1.46],[-.02,.05,1.46],[-.02,.29,1.26]);
      beam([-.025,-.13,1.53],[-.025,.1,1.62],.065,.025,ink);
    } else {
      box(-.02,0,1.605,.01,.087,.32,ink);
      box(-.02,0,1.32,.01,.088,.09,ink);
    }
  }
  start('tape');
  for (const x of [-3,0,3]) {
    box(x,0,.46,.055,.055,1.02,ink);
    box(x,0,.93,.063,.063,.105,orange);
  }
  const sag=i=>[-3+i*.25,0,.84-.125*Math.sin((i%12)*Math.PI/12)];
  for(let i=0;i<24;i++) beam(sag(i),sag(i+1),.09,.018,i%2?red:chalk);
  start('fence');
  for (const x of [-1.46,1.46]) {
    box(x,0,.55,.08,.07,1.1,steel);
    box(x,0,.045,.105,.62,.09,ink);
    box(x,0,1.1,.09,.08,.09,orange);
  }
  for(const z of [.23,1.06]) box(0,0,z,2.9,.055,.07,steel);
  for(let i=-8;i<=8;i++) box(i*.16,0,.64,.026,.026,.81,steel);
  for(const side of [-1,1]) box(0,side*.04,.79,.83,.035,.25,orange);

  // Collision boxes are local dimensions in metres, centered at ground level plus half height.
  start('hay-bale',[1.5,.8,.78]);
  box(0,0,.39,1.5,.8,.78,'D19A44');
  for (let i=0;i<13;i++) {
    const x=.73*Math.sin(12.32*i), z=.047+.056*i;
    for (const side of [-1,1]) {
      box(x*.65,.403*side,z,.48,.012,.026,i%2?'AE7533':'E8BB61');
      box(.754*side,x*.22,z,.014,.34,.03,i%3?'C68A3D':'EDC774');
    }
    box((i-6)*.112,0,.786,.068,.79,.015,i%3?'E6B054':'FFCD69');
  }
  for (const x of [-.43,.43]) box(x,0,.401,.047,.84,.804,'755937');

  start('tire-wall',[2.10,.70,.88]);
  for (const x of [-.7,0,.7]) for(let j=0;j<4;j++) {
    const paint=(x===0)===(j%2===0)?'D64931':'22282C';
    const ring=(r,z)=>circle(14,t=>[x+r*Math.cos(t),r*Math.sin(t),z+j*.22]);
    const section=[[.17,.01],[.30,.01],[.346,.04],[.346,.18],[.30,.21],[.17,.21],[.17,.01]];
    for(let i=1;i<section.length;i++) join(ring(...section[i-1]),ring(...section[i]),i===6?dark:paint);
  }
  for(const x of [-.7,0,.7]) for (const side of [-1,1])
    box(x,side*.347,.44,.042,.015,.86,steel);

  const letters={
    S:['111','100','111','001','111'],T:['111','010','010','010','010'],
    A:['010','101','111','101','101'],R:['110','101','110','101','101'],
    F:['111','100','110','100','100'],I:['111','010','010','010','111'],
    N:['10001','11001','10101','10011','10001'],H:['101','101','111','101','101'],
    C:['111','100','100','100','111'],P:['111','101','111','100','100']
  };
  function label(word,x,z,size) {
    let y=-(Array.from(word).reduce((sum,c)=>sum+letters[c][0].length+1,0)-2)*size/2;
    for(const c of word) {
      letters[c].forEach((row,i)=>{
        for (const run of row.matchAll(/1+/g)) {
          const width=run[0].length;
          box(x,y+(run.index+(width-1)/2)*size,z+(2-i)*size,.027,width*size,size,chalk);
        }
      });
      y+=(letters[c][0].length+1)*size;
    }
  }
  for(const finish of [false,true]) {
    start(finish?'finish':'start');
    const color=finish?red:green;
    for(const side of [-1,1]) {
      const y=side*6.25;
      box(0,y,2.35,.55,.5,4.7,ink);
      box(0,y,1.15,.56,.52,2.3,color);
      for(const z of [.26,2.2,3.96]) box(0,y,z,.57,.53,.14,chalk);
      for(let k=0;k<3;k++) box(-.29,y,2.72+k*.37,.08,.25,.24,finish?orange:'62ED85');
    }
    box(0,0,4.77,.59,13,1.3,ink);
    box(0,0,5.41,.61,13,.10,color);
    label(finish?'FINISH':'START',-.318,4.77,.186);
    for(const side of [-1,1]) for(let k=0;k<8;k++) for(let j=0;j<3;j++)
      box(-.31,side*(3.49+.39*k),4.37+j*.39,.02,.39,.39,(k+j)%2?chalk:finish?ink:green);
  }
  start('timing-gate');
  for(const y of [-6,6]) {
    for(const dx of [-1,1]) for(const dy of [-1,1])
      beam([dx*.31,y+dy*.22,0],[0,y,.87],.04,.04,steel);
    box(0,y,1,.09,.09,.55,ink);
    box(0,y,1.31,.31,.26,.38,orange);
    box(-.164,y,1.34,.025,.19,.16,ink);
    box(-.18,y,1.35,.02,.11,.05,'61FF98');
    tube([0,y,1.32],[0,y-Math.sign(y)*.23,1.32],.09,.078,dark);
  }
  start('checkpoint');
  post();
  box(0,0,1.5,.06,1.06,.89,chalk);
  box(-.036,0,1.5,.02,.99,.82,blue);
  label('CP',-.064,1.5,.107);

  function person(role,jacket,skin) {
    start(role);
    const camera=role==='photographer', flag=role==='marshal';
    const hair='482E22';
    for (const side of [-1,1]) {
      const ankle=[side*.09,side*.155,.105], knee=[side*.04-.045,side*.135,.51];
      box(ankle[0]-.05,ankle[1],.063,.26,.126,.125,ink);
      tube(ankle,knee,.062,.085,'304255');
      tube(knee,[0,side*.092,.92],.09,.104,'334B64');
      const shoulder=[0,side*.202,1.39];
      const elbow=camera?[-.202,side*.257,1.28]:side<0?[-.04,-.268,1.12]:[-.095,.46,flag?1.29:1.54];
      const hand=camera?[-.25,side*.103,1.58]:side<0?[-.104,-.234,.89]:[-.18,.51,flag?1.55:1.83];
      tube(shoulder,elbow,.086,.067,jacket);
      tube(elbow,hand,.072,.045,jacket);
      profile(hand[0],hand[1],[[hand[2]-.065,.043],[hand[2],.058],[hand[2]+.063,.042]],skin,6);
    }
    profile(0,0,[[.82,.137,.176],[1.1,.128,.166],[1.37,.149,.232],[1.46,.108,.195]],jacket);
    box(-.146,0,1.165,.022,.021,.55,ink);
    tube([0,0,1.42],[0,0,1.56],.069,.065,skin);
    profile(-.022,0,[[1.49,.072,.06],[1.56,.111,.091],[1.685,.104,.09],[1.72,.08,.075]],skin);
    box(-.133,0,1.595,.036,.033,.042,skin);
    for (const side of [-1,1]) box(-.129,.04*side,1.624,.016,.021,.011,hair);
    profile(0,0,[[1.67,.139,.111],[1.747,.106,.093],[1.778,.06,.054]],flag?ink:hair);
    if (flag) {
      box(-.137,0,1.683,.16,.206,.018,ink);
      for(const z of [1.06,1.22]) profile(0,0,[[z,.155,.222],[z+.054,.155,.222]],chalk);
      for(const y of [-.097,.097]) box(-.134,y,1.347,.026,.043,.206,chalk);
      beam([-.18,.51,1.35],[-.18,.68,2.23],.025,.025,ink);
      for(let i=0;i<5;i++) box(-.18+.043*Math.sin(i*1.5),.725+i*.12,2.04-.022*i,.085,.131,.36,yellow);
    } else if (camera) {
      box(-.22,0,1.594,.14,.226,.146,ink);
      box(-.22,0,1.678,.126,.085,.046,dark);
      tube([-.25,0,1.59],[-.54,0,1.59],.064,.082,chalk,12);
      for (const x of [-.34,-.45,-.54]) tube([x,0,1.59],[x-.03,0,1.59],.084,.084,ink,12);
      tube([-.57,0,1.59],[-.575,0,1.59],.065,.065,'225B75',12);
    } else {
      profile(0,0,[[1.662,.14,.113],[1.70,.14,.113],[1.79,.061,.056]],blue);
      profile(0,0,[[1.428,.132,.158],[1.497,.128,.15]],yellow);
    }
  }
  person('marshal',orange,'BD805A');
  person('photographer','356256','915436');
  person('spectator',red,'E2AC7E');
  return props;
}

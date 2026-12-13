// Easy preserves the original speed-sensitive assist. On Hard the car
// keeps its heading when the driver lets go, even when the road bends.
export const modes={
  easy:  {label:'Easy',  multiplier:1,    assist:1,   centering:1,  alignment:1},
  medium:{label:'Medium',multiplier:1.25, assist:.5,  centering:.3, alignment:.55},
  hard:  {label:'Hard',  multiplier:1.5,  assist:.05, centering:0,  alignment:.05}
}
export const isMode=value=>typeof value==='string'&&Object.hasOwn(modes,value)
export const modeTitle=level=>modes[level].label+' · '+modes[level].multiplier+'×'
// All modes share the same timed recovery rules and leaderboard limits.
export const recoveryLimit=4
export const recoverySeconds=5
// 10,000 points for a six-minute Easy climb, including any penalty time.
export const scoreBase=360000*10000
export const points=(level,ms)=>Math.round(scoreBase*modes[level].multiplier/ms)
export const formatPoints=value=>value.toLocaleString('en-US')

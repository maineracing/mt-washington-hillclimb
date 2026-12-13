import {DatabaseSync} from 'node:sqlite'
import {readFileSync,readdirSync} from 'node:fs'

// Minimal D1 interface for local development and tests.
export function localDB(file=':memory:'){
  const db=new DatabaseSync(file)
  db.exec('CREATE TABLE IF NOT EXISTS migrations (name TEXT PRIMARY KEY)')
  const folder=new URL('./drizzle/',import.meta.url)
  for(const name of readdirSync(folder).filter(f=>f.endsWith('.sql')).sort()){
    if(db.prepare('SELECT 1 FROM migrations WHERE name=?').get(name))continue
    db.exec('BEGIN IMMEDIATE')
    db.exec(readFileSync(new URL(name,folder),'utf8'))
    db.prepare('INSERT INTO migrations VALUES (?)').run(name)
    db.exec('COMMIT')
  }
  return {
    prepare(sql){
      const stmt=db.prepare(sql)
      const query=(...values)=>({results:stmt.all(...values)})
      return {all:()=>query(),bind:(...values)=>({all:()=>query(...values)})}
    },
    batch(stmts){
      db.exec('BEGIN IMMEDIATE')
      try{
        const result=stmts.map(s=>s.all())
        db.exec('COMMIT')
        return result
      }catch(e){db.exec('ROLLBACK');throw e}
    },
    close(){db.close()}
  }
}

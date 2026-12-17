import {DatabaseSync} from 'node:sqlite'
import {readFileSync,readdirSync} from 'node:fs'

// Minimal D1 interface for local development and tests.
export function localDB(file=':memory:',folder=new URL('./drizzle/',import.meta.url)){
  const db=new DatabaseSync(file)
  try{
    db.exec('CREATE TABLE IF NOT EXISTS migrations (name TEXT PRIMARY KEY)')
    for(const name of readdirSync(folder).filter(f=>f.endsWith('.sql')).sort()){
      db.exec('BEGIN IMMEDIATE')
      try{
        if(!db.prepare('SELECT 1 FROM migrations WHERE name=?').get(name)){
          db.exec(readFileSync(new URL(name,folder),'utf8'))
          db.prepare('INSERT INTO migrations VALUES (?)').run(name)
        }
        db.exec('COMMIT')
      }catch(e){
        if(db.isTransaction)db.exec('ROLLBACK')
        throw e
      }
    }
  }catch(e){db.close();throw e}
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
      }catch(e){if(db.isTransaction)db.exec('ROLLBACK');throw e}
    },
    close(){db.close()}
  }
}

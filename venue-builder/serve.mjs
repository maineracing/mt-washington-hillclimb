import {builder,portNumber} from './server.mjs';

const port=portNumber(process.env.PORT??'8150');
builder().listen(port,'127.0.0.1',()=>console.log('Venue Builder at http://127.0.0.1:'+port+'/'));

const assert=require('node:assert/strict');
const {calibrationBackup,openCalibration,factoryRx,rxRecord,rxLoad}=require('../web/calibration.js');
const data=require('./fixture.cjs')(), base=factoryRx(data.buffer);
const acal=calibrationBackup(data.buffer).bytes;
assert.equal(acal.length,8292);
assert.deepEqual(openCalibration(acal.buffer).base,base);
assert.deepEqual(calibrationBackup(data.buffer.slice(0x3a0000)).bytes,acal);
for(const i of [0,4,8,8199,8200,8287,8291]){
  const broken=acal.slice();broken[i]^=1;
  assert.throws(()=>openCalibration(broken.buffer));
}
assert.throws(()=>openCalibration(acal.buffer.slice(1)));
assert.equal(base.bands,2);
assert.equal(base.trim,500);
assert.equal(base.hz,50);
assert.equal(base.lna,-3);
for(const [hz,db] of [[125,-2],[0,0],[-2500,20],[2450,-20]]){
  assert.deepEqual(rxLoad(base,rxRecord(base,hz,db).buffer),{hz,db});
}
for(const pair of [[2451,0],[0,21],[0,-21],[NaN,0],[1.5,0]])assert.throws(()=>rxRecord(base,...pair));
const record=rxRecord(base,125,-2);
const other=data.slice();
other[0x3ff015]^=1;
assert.throws(()=>rxLoad(factoryRx(other.buffer),record.buffer));
other[0x3ff015]^=1;
for(const pos of [0x3a0400,0x3a0064,0x3ff008]){
  data[pos]^=1;
  assert.throws(()=>factoryRx(data.buffer));
  data[pos]^=1;
}
process.stdout.write(data);
process.stdout.write(record);

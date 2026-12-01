/** Canonical IEEE CRC-32 used by LBRSTUD2. This is a corruption check, not authentication. */
const CRC_TABLE=new Uint32Array(256);
for(let i=0;i<256;i++) {
  let crc=i;
  for(let bit=0;bit<8;bit++) crc=(crc&1)?(crc>>>1)^0xEDB88320:(crc>>>1);
  CRC_TABLE[i]=crc>>>0;
}
export function crc32(bytes: Uint8Array,start=0,end=bytes.length): number {
  if(!Number.isInteger(start)||!Number.isInteger(end)||start<0||end>bytes.length||start>end)
    throw new RangeError('Invalid CRC interval');
  let crc=0xFFFFFFFF;
  for(let i=start;i<end;i++)crc=(crc>>>8)^CRC_TABLE[(crc^bytes[i])&0xFF];
  return (crc^0xFFFFFFFF)>>>0;
}
export function crc32Hex(bytes:Uint8Array):string {return crc32(bytes).toString(16).padStart(8,'0');}
export function digestHex(bytes:Uint8Array):string {
  const hash=crc32(bytes);
  return hash.toString(16).padStart(8,'0');
}

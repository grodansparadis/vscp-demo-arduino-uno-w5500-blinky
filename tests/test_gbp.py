import unittest

def crc(data):
    c=0xffff
    for b in data:
        c ^= b<<8
        for _ in range(8): c=((c<<1)^0x1021 if c&0x8000 else c<<1)&0xffff
    return c

def encode(cls,typ,guid,data=b''):
    assert len(guid)==16 and len(data)<=8
    f=bytearray(36+len(data)+2)
    f[0]=0x10; f[1:3]=(0x100).to_bytes(2,'big')
    f[14:16]=cls.to_bytes(2,'big');f[16:18]=typ.to_bytes(2,'big')
    f[18:34]=guid;f[34:36]=len(data).to_bytes(2,'big')
    f[36:36+len(data)]=data
    f[-2:]=crc(f[1:-2]).to_bytes(2,'big')
    return bytes(f)

class TestGBP(unittest.TestCase):
    def test_crc_standard_vector(self):self.assertEqual(crc(b'123456789'),0x29b1)
    def test_layout(self):
        f=encode(20,9,bytes(range(16)),b'\x01\x02\xff')
        self.assertEqual(len(f),41)
        self.assertEqual(f[0],0x10)
        self.assertEqual(f[14:18],bytes([0,20,0,9]))
        self.assertEqual(f[18:34],bytes(range(16)))
        self.assertEqual(f[34:36],b'\x00\x03')
        self.assertEqual(f[-2:],crc(f[1:-2]).to_bytes(2,'big'))
    def test_corruption(self):
        f=bytearray(encode(30,2,bytes(16)))
        f[15]^=1
        self.assertNotEqual(int.from_bytes(f[-2:],'big'),crc(f[1:-2]))
    def test_start_stop_distinct(self):
        a=encode(30,2,bytes(16));b=encode(30,3,bytes(16))
        self.assertNotEqual(a,b)

if __name__=='__main__':unittest.main()

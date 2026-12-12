"""js8air.py - the transmission as a USB receiver hears it (the emulator's tx_air_audio, 12 kHz) through the app's own decoder on the PC and the independent JS8Call unpacker.
python -I host/js8air.py build/air1.wav (make waves builds the tools)"""
import os,wave,numpy as np,subprocess,sys
W=os.path.abspath('build')
w=wave.open(sys.argv[1]); x=np.frombuffer(w.readframes(10**9),'<i2').astype(float)
print('len',len(x)/12000,'peak',abs(x).max())
x=np.concatenate([np.zeros(6000),x,np.zeros(48000)]); x=x/max(1,abs(x).max())*6000+np.random.default_rng(1).normal(0,float(sys.argv[2]) if len(sys.argv)>2 else 300,len(x))
n=int(len(x)*.8); y=np.interp(np.arange(n)*1.25,np.arange(len(x)),x)
out=subprocess.run([W+'/js8dec.exe','0'],input=y.astype('<i2').tobytes(),capture_output=True,timeout=100).stdout.decode()
print(out)
q='\n'.join('D\t%s\t%s'%(l.split()[4],l.split()[5]) for l in out.splitlines() if l.startswith('F '))
print(subprocess.run([W+'/js8msg.exe','data/js8call.jsc'],input=q+'\n',capture_output=True,text=True,encoding='latin1').stdout)

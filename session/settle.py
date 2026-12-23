# settle.py: the hunks of a conflicted file, each side by its lines; used by the merges' own scripts
import re,subprocess
def read(f): return open('/home/user/Ambitious/'+f).read()
def write(f,t): open('/home/user/Ambitious/'+f,'w').write(t)
HUNK=re.compile(r'<<<<<<< [^\n]*\n(.*?)=======\n(.*?)>>>>>>> [^\n]*\n',re.S)
def settle(f,fn):
    t=read(f); n=[0]
    def one(m): n[0]+=1; return fn(n[0],m.group(1),m.group(2))
    t=HUNK.sub(one,t); assert '<<<<<<<' not in t and '>>>>>>>' not in t,f; write(f,t); print(f,n[0],'hunks settled')
def show(rev,f): return subprocess.run(['git','-C','/home/user/Ambitious','show',rev+':'+f],capture_output=True,text=True).stdout
def row(t,start): 
    r=[l for l in t.split('\n') if l.startswith(start)]; assert len(r)==1,(start,len(r)); return r[0]

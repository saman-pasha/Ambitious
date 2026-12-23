# words3.py FILE OURS BASE THEIRS -- a three-way merge of a prose file word by word: git merge-file on one token a line; says what conflicts
import re,subprocess,sys,tempfile,os
f,o,b,t=sys.argv[1:5]
root=sys.argv[5] if len(sys.argv)>5 else '/home/user/Ambitious'   # the tree the merged file is written into
def show(r): return subprocess.run(['git','-C','/home/user/Ambitious','show',r+':'+f],capture_output=True,text=True,check=True).stdout
tok=re.compile(r'\n|[^\S\n]+|[^\s;,()`]+|[;,()`]')
d=tempfile.mkdtemp()
def put(n,s):
    p=os.path.join(d,n); open(p,'w').write(''.join((x if x!='\n' else '<NL>')+'\n' for x in tok.findall(s))); return p
A,B,C=put('ours',show(o)),put('base',show(b)),put('theirs',show(t))
r=subprocess.run(['git','merge-file','-p','--diff3',A,B,C],capture_output=True,text=True)
out=r.stdout
n=len(re.findall(r'^<<<<<<< ',out,re.M))
print('conflicts of words:',n)
for m in re.finditer(r'^<<<<<<< [^\n]*\n(.*?)^\|\|\|\|\|\|\| [^\n]*\n(.*?)^=======\n(.*?)^>>>>>>> [^\n]*\n',out,re.S|re.M):
    j=lambda s:''.join('\n' if x=='<NL>' else x for x in s.split('\n')[:-1])
    print('--- ours:',j(m.group(1))[:1500]); print('--- base:',j(m.group(2))[:1500]); print('--- theirs:',j(m.group(3))[:1500])
if n==0:
    txt=''.join('\n' if x=='<NL>' else x for x in out.split('\n')[:-1])
    open(root+'/'+f,'w').write(txt); print('written')
else: open('/tmp/claude-0/s/892025117140/scratchpad/chk/words3.out','w').write(out)

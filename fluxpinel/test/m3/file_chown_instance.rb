# File#chown
path = "/tmp/fluxpinel_chown_#{$$}"
f = File.open(path, "w")
p f.chown(nil, nil), f.chown(-1, -1), f.chown(Process.uid, Process.gid)
begin; f.chown(1); rescue ArgumentError => e; p e.message; end
begin; f.chown("a", 1); rescue TypeError => e; p e.message; end
f.close
begin; f.chown(nil, nil); rescue IOError => e; p e.message; end
File.delete(path)
begin; $stdin.chown(nil, nil); rescue NoMethodError => e; p e.class; end

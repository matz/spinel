# --emit-rbs writes Module for a value that may be a module, File for a
# method that answers File.open, and IO for one that may answer another IO.
module M
end
def name_of(m) = m.name
def open_self = File.open(__FILE__)
def out(f) = f ? open_self : $stdout
p name_of(M)
p name_of(String)
f = open_self
p f.mtime.year > 2000
f.close
p out(false).fileno

# IO.popen given a list runs the program the list names, a list of one String
# too: the name is no command line, and no shell reads it.
def try
  p yield
rescue SystemCallError => e
  puts e.message
end

line = "echo a | tr a b"
try { IO.popen([line], &:read) }
try { IO.popen([line]) }
try { IO.popen([line], "w") { 1 } }
try { IO.popen([line], "r+", &:read) }
try { IO.popen([{ "A" => "b" }, line], &:read) }
try { IO.popen({ "A" => "b" }, [line], &:read) }
try { IO.popen([line, { err: File::NULL }], &:read) }
try { IO.popen([{ "A" => "b" }, line, { err: File::NULL }], &:read) }
try { IO.popen([line], err: File::NULL, &:read) }
list = []
list << line
try { IO.popen(list, &:read) }
p list

try { IO.popen(["echo"], &:read) }
try { IO.popen([{ "A" => "b" }, "echo"], &:read) }
try { IO.popen([["echo", "name"]], &:read) }
try { IO.popen([line, "x"], &:read) }
try { IO.popen(line, &:read) }
try { IO.popen({ "A" => "b" }, "echo $A", &:read) }

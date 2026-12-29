# IO#sysseek takes :SET, :CUR and :END for its second argument, as IO#seek does.
def try(label)
  r = begin
    yield
  rescue TypeError, ArgumentError, SystemCallError, NoMethodError => e
    "#{e.class}: #{e.message}"
  end
  puts "#{label} #{r.inspect}"
end

class Whence
  def to_int = 0
end

path = "sysseek_symbol_whence.tmp"
File.write(path, "hello world")
File.open(path, "r+") do |f|
  try("SET") { f.sysseek(2, :SET) }
  try("CUR") { f.sysseek(1, :CUR) }
  try("END") { f.sysseek(-1, :END) }
  try("read") { f.sysread(1) }
  try("default") { f.sysseek(4) }
  try("IO::SEEK_CUR") { f.sysseek(1, IO::SEEK_CUR) }
  try("Integer") { f.sysseek(0, 2) }
  try("to_int") { f.sysseek(3, Whence.new) }
  try("unknown") { f.sysseek(0, :NO) }
  try("String") { f.sysseek(0, "SET") }
  try("nil") { f.sysseek(0, nil) }

  # one that is known only at run time
  [:SET, 0, :END, nil].each { |w| try("each #{w.inspect}") { f.sysseek(0, w) } }

  # on a value of any class
  [f, 3].each do |x|
    try("any SET") { x.sysseek(1, :SET) }
    try("any CUR") { x.sysseek(1, :CUR) }
    try("any 0") { x.sysseek(4, 0) }
    try("any default") { x.sysseek(5) }
    try("any unknown") { x.sysseek(0, :NO) }
    try("any nil") { x.sysseek(0, nil) }
    [:END, 0].each { |w| try("any each #{w.inspect}") { x.sysseek(0, w) } }
  end
end
File.delete(path)

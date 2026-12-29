# A splat into a class method of a builtin, with a block written on the call: each number of arguments the list can hold
# makes the call with the block, whose next, break and return are the caller's
PATH = "splat_written_block.tmp"
def write(*a)
  File.open(*a) do |f|
    next 5 if a.size > 2
    return :early if a[1] == "r"
    f.write("one\ntwo\n")
  end
end
p write(PATH, "w"), write(PATH, "r"), write(PATH, "a", 0644)
begin
  write
rescue ArgumentError => e
  puts e.message
end

def first_line(*a) = File.open(*a) { |f| f.gets }
p first_line(PATH), first_line(PATH, "r")

def sizes(*a)
  n = []
  File.foreach(*a) { |l| n << l.size }
  n
end
p sizes(PATH), sizes(PATH, 2)
def upto_break(*a) = IO.foreach(*a) { |l| break l }
p upto_break(PATH)
File.delete(PATH)

def in_dir(*a) = Dir.chdir(*a) { |d| [d, a.size] }
p in_dir("/")
def globbed(*a) = Dir.glob(*a) { |x| puts x }
globbed("/et[c]")
def children(m, *a)
  r = []
  Dir.each_child(*a) { |x| r << x.size * m }
  r.sum > 0
end
p children(2, "/")
begin
  children(2, "/", "/")
rescue ArgumentError => e
  puts e.message
end
def entries(*a)
  r = []
  Dir.foreach(*a) { |x| r << x }
  r.include?("..")
end
p entries("/")
def counted(*a) = Hash.new(*a) { |h, k| h[k] = k.size }
p counted["abc"]

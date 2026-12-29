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

DIR = "splat_written_block_dir"
Dir.mkdir(DIR)
File.write("#{DIR}/one.txt", "1")
File.write("#{DIR}/three.txt", "3")
def in_dir(*a) = Dir.chdir(*a) { |d| [d, a.size, File.exist?("one.txt")] }
p in_dir(DIR)
def globbed(*a) = Dir.glob(*a) { |x| puts x }
globbed("#{DIR}/*ne.txt")
def children(m, *a)
  r = []
  Dir.each_child(*a) { |x| r << x.size * m }
  r.sort
end
p children(2, DIR)
begin
  children(2, DIR, DIR)
rescue ArgumentError => e
  puts e.message
end
def entries(*a)
  r = []
  Dir.foreach(*a) { |x| r << x }
  r.sort
end
p entries(DIR)
File.delete("#{DIR}/one.txt", "#{DIR}/three.txt")
Dir.rmdir(DIR)
def counted(*a) = Hash.new(*a) { |h, k| h[k] = k.size }
p counted["abc"]

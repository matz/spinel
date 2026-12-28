# Kernel.open, a super into it, and the calls with a splat
p Kernel.open("/dev/null") { |f| f.read }
p Kernel.open("/dev/null", "r").class, Kernel.open("/dev/null", mode: "r") { |f| f.class }
begin
  Kernel.open("/no/such/file")
rescue SystemCallError => e
  p e.class, e.message
end
begin
  Kernel.open
rescue ArgumentError => e
  puts e.message
end
p Kernel.send(:open, "/dev/null").read, Kernel.respond_to?(:open)

class Opener
  def open(path, mode = "r", &blk)
    puts "open #{path}"
    super
  end
end
p Opener.new.open("/dev/null") { |f| f.read }, Opener.new.open("/dev/null").class

class Any
  def open(*args, **opts, &blk) = super(*args, **opts, &blk)
  def self.open(path) = super(path)
end
p Any.new.open("/dev/null", mode: "r") { |f| f.read }, Any.new.open("/dev/null", "r").read
p Any.open("/dev/null").class

# a splat, with keywords beside it
def bare(*args, &blk) = open(*args, &blk)
def named(*args, &blk) = Kernel.open(*args, &blk)
def file(*args, **opts, &blk) = File.open(*args, **opts, &blk)
def made(*args, **opts) = File.new(*args, **opts)
p bare("/dev/null") { |f| f.read }, bare("/dev/null", "r").read
p named("/dev/null") { |f| f.read }, named("/dev/null", "r").read
p file("/dev/null", mode: "r") { |f| f.read }, file("/dev/null").read, file("/dev/null", "r", encoding: "UTF-8").read
p made("/dev/null", mode: "r").read
begin
  bare
rescue ArgumentError => e
  puts e.message
end

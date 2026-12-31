# A send by a run-time name on a class, with an argument a define_method would
# take: define_method is one of the methods the name may mean, and a program
# that never means it runs. (It was refused.)
class Config
  def self.width(*args) = p([:width, args])

  def self.set(name) = send(name.to_sym, :v)
  def self.pub(name) = public_send(name.to_sym, :v)
  def self.two(name) = send(name.to_sym, "v", 1)
  def self.all(name, *args) = send(name.to_sym, *args)
  def self.with(name, &blk) = send(name.to_sym, :v, &blk)

  def self.each_of(names)
    names.each do |s|
      name = s.to_sym
      send(name, :each)
    end
  end
end

Config.set("width")
Config.pub("width")
Config.two("width")
Config.all("width", :v, 2)
Config.with("width") { 1 }
Config.each_of(["width"])

module Tool
  def self.show(x) = p(x)
  def self.run(name) = send(name.to_sym, :tool)
end

Tool.run("show")

# One that does mean it, with no body to give: it raises, and defines nothing.
begin
  Config.set("define_method")
rescue ArgumentError, NotImplementedError
  puts "raised"
end
p Config.method_defined?(:v)

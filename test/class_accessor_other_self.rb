# A block of a class body that reads the class's own accessor, run under another
# self: an object without the method raises, and is not handed the class's value.
class Item; end

class Flags
  def initialize(names) = @names = names
  def lobby? = @names.include?("LOBBY")
end

class App
  @title = nil
  @flags = nil
  def self.configure(title, flags)
    @title = title
    @flags = flags
  end
  class << self
    attr_reader :title
    attr_accessor :flags
  end

  def self.route(name, &block) = (@routes ||= {})[name] = block
  def self.run(name, other) = other.instance_exec(&@routes[name])

  route(:bare) { p title }
  route(:written) { p self.title }
  route(:write) do
    self.flags = Flags.new([])
    p :written
  end
  route(:flag) { { "lobby" => flags.lobby? } }
end

App.configure("app", Flags.new(["LOBBY"]))
p App.run(:flag, App)
%i[bare written write].each do |name|
  [App, Item.new, 3, "text", nil].each do |other|
    App.run(name, other)
  rescue NameError => e
    puts "#{e.class}: #{e.message}"
  end
end
p App.run(:flag, App)

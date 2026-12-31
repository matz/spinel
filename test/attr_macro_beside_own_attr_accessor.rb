# A class-body macro that declares attributes after other calls, in a program where some class has its own attr_accessor
class Macro
  def self.fields = @fields ||= []
  def self.opts = @opts ||= {}
  def self.field(*names, default: nil)
    puts "field #{names.inspect}"
    names.each { |n| attr_accessor n }
    fields.concat(names)
  end
  def self.one(name, kind)
    fields << name
    opts[name] = kind.to_s
    attr_reader name
    attr_writer name if kind == :rw
  end
  def self.note(*names)
    @log ||= []
    @log << names.size
    p names
    names.each do |n|
      @log << n.to_s
      attr_accessor n
    end
    @log
  end
  field :id, :title
  one :size, :rw
  one :kind, :ro
  note(:x, :y)
  puts "log #{@log.inspect}"
  def initialize(k) = @kind = k
end
m = Macro.new(:k)
m.id = 1
m.title = "t"
m.size = 3
m.x = m.y = 4
p m.id, m.title, m.size, m.kind, m.x + m.y
p Macro.fields, Macro.opts, m.respond_to?(:kind=), m.respond_to?(:size=)
class Q
  def self.attr_accessor(*n)
    puts "own #{n.inspect}"
    super
  end
  attr_accessor :q
end
class R
  def attr_accessor(*n) = [:r, n]
  def attr_reader(n) = [:rr, n]
end
q = Q.new
q.q = 5
p q.q, R.new.attr_accessor(:z), R.new.attr_reader(1)

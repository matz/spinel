# A class macro handed a class in its options, or among a list: the methods
# it defines by a name it computes read that class.
class Part
  def label = "part"
end

class Options
  # an options Hash, a default where it holds none
  def self.option(name, opts = {})
    type = opts.fetch(:type, String)
    required = opts[:required]
    define_method("#{name}=") do |v|
      raise ArgumentError, "#{name} is required" if required && v.nil?
      raise TypeError, "#{name} wants #{type}" unless v.nil? || v.is_a?(type)
      instance_variable_set("@#{name}", v)
    end
    define_method(name) { instance_variable_get("@#{name}") }
  end
  option :size, type: Integer, required: true
  option :title

  # keywords, tested for truth
  def self.typed(name, **opts)
    type = opts[:type] || String
    define_method("#{name}_type") { type }
    if opts[:type]
      define_method("#{name}_given") { opts[:type] }
    else
      define_method("#{name}_given") { nil }
    end
    define_method("#{name}_part") { type.new.label } if opts[:build] && opts[:type]
  end
  typed :a, type: Integer
  typed :b
  typed :c, type: Part, build: true

  # an optional parameter given its value in the body
  def self.default(name, type = nil, limit: nil)
    type ||= String
    limit ||= 3
    define_method(name) { [type, limit] }
  end
  default :d
  default :e, Part, limit: 5

  # a list of classes
  def self.one_of(name, *types)
    define_method(name) { |v| types.any? { |t| t === v } }
  end
  one_of :text?, String, Symbol

  # a Hash of names and classes
  def self.fields(table)
    table.each { |name, type| define_method("#{name}_field") { type } }
  end
  fields x: Integer, y: Part
end

o = Options.new
o.size = 3
o.title = "t"
p o.size, o.title
[[:size=, nil], [:size=, "x"], [:title=, 1]].each do |name, v|
  o.public_send(name, v)
rescue ArgumentError, TypeError => e
  puts e.message
end
p o.a_type, o.a_given, o.b_type, o.b_given, o.c_type, o.c_given, o.c_part
p o.respond_to?(:a_part), o.text?("s"), o.text?(:s), o.text?(1)
p o.x_field, o.y_field, o.d, o.e

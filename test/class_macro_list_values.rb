# A class method a class body calls that works its list of names out before it
# declares them: map, reject, uniq, sort, flatten, zip and their kin, the
# in-place forms, `list -= skipped`, `first, *rest = names`, a Hash of options
# merged with its defaults, and a check of what the class already has.
class Lists
  def self.symbols(*names)
    names = names.map(&:to_sym)
    attr_accessor(*names)
  end
  symbols "a", "b"

  def self.nested(*names)
    names.flatten.uniq.compact.sort.each { |n| attr_reader n }
    define_method(:order) { names.flatten.compact.sort }
  end
  nested :d, [:c, [:d]], nil

  def self.in_place(*names)
    names.map!(&:to_sym)
    names.uniq!
    names.reject! { |n| n == :skip }
    define_method(:kept) { names }
    attr_accessor(*names)
  end
  in_place "e", "f", "e", "skip"

  def self.picked(*names, only: nil, except: [], **options)
    list = names
    list &= only if only
    list -= except
    options = { prefix: "p" }.merge(options)
    list.each do |n|
      name = :"#{options[:prefix]}_#{n}"
      next if method_defined?(name)
      attr_accessor name
    end
    rest = options.except(:prefix)
    rest.each_pair { |k, v| define_method(k) { v } }
    names.zip(list).each { |n, at| define_method("#{n}?") { at } }
  end
  picked :a, :b, :c, only: [:a, :b], except: [:b], size: 4
  picked :a, :d, prefix: "p"

  def self.head(*names)
    first, *rest = names
    attr_reader first
    rest.each { |n| attr_writer n }
    define_method(:lead) { first }
    define_method(:others) { rest }
  end
  head :q, :r, :s

  def self.prefixed(*names, **options)
    prefix = options.fetch(:prefix, "q")
    names.each do |n|
      full = [prefix, n].join("_").to_sym
      attr_accessor full
    end
  end
  prefixed :one
  prefixed :one, prefix: "zz"

  def self.hidden(*names) = private(*attr_accessor(*names))
  hidden :pa, :pb

  def self.numbered(*names)
    i = 0
    seen = "p"
    names.each do |n|
      i += 1
      seen += "_#{n}"
      attr_accessor :"#{n}#{i}"
    end
    define_method(:count) { i }
    define_method(:seen) { seen }
  end
  numbered :m, :n
end
l = Lists.new
l.a = 1
l.b = 2
p l.a, l.b, l.order, l.kept
l.p_a = 3
p l.p_a, l.size, l.a?, l.b?, l.c?, l.d?
p l.lead, l.others, l.q
l.q_one = 4
l.zz_one = 5
p l.q_one, l.zz_one
begin
  l.pa
rescue NoMethodError => e
  puts e.message
end
p l.count, l.seen
p Lists.instance_methods(false).sort
p Lists.private_instance_methods(false).sort

# the list a method made of the names is the one object each read answers,
# also where the macro changes it between two methods
class Shared
  def self.m(*names)
    define_method(:before) { names }
    names.uniq!
    define_method(:after) { names }
  end
  m :b, :a, :b
end
p Shared.new.before, Shared.new.before.equal?(Shared.new.after)

# a method the class or its superclass has is left alone, a private one is not
module Mixed
  def mixed = "Mixed#mixed"
end
class Base
  def self.fill(*names)
    names.each { |n| attr_accessor n unless method_defined?(n) }
  end
  def z = "Base#z"
  private def quiet = "quiet"
end
class Filled < Base
  include Mixed
  fill :z, :mixed, :quiet, :fresh
end
f = Filled.new
p f.z, f.mixed, f.quiet, f.fresh
p Filled.instance_methods(false).sort

# a `*rest` the macro assigns again, which a method it defines reads
class Rest
  def self.m(*names)
    names = names + [:z]
    define_method(:c) { names }
  end
  m :a, :b
  def self.n(*names)
    names = names.reverse
    attr_accessor(*names)
    define_method(:turned) { names }
  end
  n :x, :y
end
p Rest.new.c, Rest.new.turned, Rest.instance_methods(false).sort

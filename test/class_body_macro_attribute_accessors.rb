# A class-body macro that builds its accessors' text in an Array, loops over
# its names, and sets a class variable from an argument or its block.
class Module
  def shared_reader(*syms, instance_reader: true, instance_accessor: true, default: nil, location: nil)
    raise TypeError, "not on a singleton class" if singleton_class?
    location ||= caller_locations(1, 1).first

    definition = []
    syms.each do |sym|
      raise NameError.new("invalid attribute name: #{sym}") unless /\A[_A-Za-z]\w*\z/.match?(sym)

      definition << "def self.#{sym}; @@#{sym}; end"
      if instance_reader && instance_accessor
        definition << "def #{sym}; @@#{sym}; end"
      end

      sym_default_value = (block_given? && default.nil?) ? yield : default
      class_variable_set("@@#{sym}", sym_default_value) unless sym_default_value.nil? && class_variable_defined?("@@#{sym}")
    end
    module_eval(definition.join(";"), location.path, location.lineno)
  end
  alias :klass_reader :shared_reader

  def shared_writer(*syms, instance_writer: true, instance_accessor: true, default: nil, location: nil)
    raise TypeError, "not on a singleton class" if singleton_class?
    location ||= caller_locations(1, 1).first

    definition = []
    syms.each do |sym|
      raise NameError.new("invalid attribute name: #{sym}") unless /\A[_A-Za-z]\w*\z/.match?(sym)
      definition << "def self.#{sym}=(val); @@#{sym} = val; end"

      if instance_writer && instance_accessor
        definition << "def #{sym}=(val); @@#{sym} = val; end"
      end

      sym_default_value = (block_given? && default.nil?) ? yield : default
      class_variable_set("@@#{sym}", sym_default_value) unless sym_default_value.nil? && class_variable_defined?("@@#{sym}")
    end
    module_eval(definition.join(";"), location.path, location.lineno)
  end

  def shared_accessor(*syms, instance_reader: true, instance_writer: true, instance_accessor: true, default: nil, &blk)
    location = caller_locations(1, 1).first
    shared_reader(*syms, instance_reader: instance_reader, instance_accessor: instance_accessor, default: default, location: location, &blk)
    shared_writer(*syms, instance_writer: instance_writer, instance_accessor: instance_accessor, default: default, location: location)
  end
  alias :klass_accessor :shared_accessor
end

$log = []
def note(x)
  $log << x
  x
end

module Settings
  $log << :body
  shared_accessor :level, default: note(3)
  $log << :between
  shared_accessor(:tags, :names) { note([]) }
  $log << :last
  shared_accessor :list, :same, default: [1]
  shared_accessor :plain
  @@kept = 7
  shared_accessor :kept
  shared_accessor :off, default: false
end
p $log
p Settings.level, Settings.tags, Settings.plain, Settings.kept, Settings.off
Settings.tags << 1
p Settings.tags, Settings.names
Settings.list << 2
p Settings.same, Settings.list.equal?(Settings.same)
Settings.plain = "set"
p Settings.plain
Settings.plain = nil
p Settings.plain

class Host
  include Settings
end
h = Host.new
h.level = 4
p Settings.level, h.level

class Limited
  shared_accessor :a, instance_reader: false, default: 1
  shared_accessor :b, instance_writer: false, default: 2
  shared_accessor :c, instance_accessor: false, default: 3
  klass_accessor :d, default: 4
  klass_reader :e, default: 5
end
p Limited.a, Limited.b, Limited.c, Limited.d, Limited.e
p %i[a b c d e].map { |m| Limited.new.respond_to?(m) }
p %i[a= b= c= d= e=].map { |m| Limited.new.respond_to?(m) }

class Again
  shared_accessor :a, default: 1
  shared_accessor :b, default: 2
end
class Again
  shared_accessor :f, default: 6
  shared_accessor :a, default: 10
  shared_accessor :b
end
p Again.f, Again.a, Again.b

class Under < Again
  def self.raise_a = self.a = 11
end
Under.raise_a
p Again.a, Under.a
Under.new.f = 12
p Again.f

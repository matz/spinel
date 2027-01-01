# Spinel has no Ractor. Libraries use the main Ractor for local storage
# and make their data shareable even in a single-Ractor program.
class Ractor
  class Error < RuntimeError; end
  class IsolationError < Error; end
  class UnsafeError < Error; end

  @main = allocate
  @main.instance_variable_set(:@locals, {})
  @store_lock = Thread::Mutex.new
  # the Methods that make_shareable took: a frozen one alone is not shareable
  @methods = ObjectSpace::WeakMap.new

  def self.new(*, **)
    raise NotImplementedError, "Ractor.new: Fluxpinel has the main Ractor only"
  end

  def self.current = @main
  def self.main = @main
  def self.main? = true
  def self.count = 1
  def self.[](key) = @main[key]

  def self.[]=(key, value)
    @main[key] = value
  end

  def self.store_if_absent(key)
    locals = @main.instance_variable_get(:@locals)
    key = __key(key)
    # a stored key takes no lock; CRuby has one lock for the absent ones
    locals.fetch(key) do
      @store_lock.synchronize { locals.fetch(key) { locals[key] = yield(nil) } }
    end
  end

  TO_SYM = String.instance_method(:to_sym)
  private_constant :TO_SYM

  def self.__key(key)
    case key
    when Symbol then key
    else
      string = String.try_convert(key)
      raise TypeError, "#{key.inspect} is not a symbol nor a string" unless string
      TO_SYM.bind_call(string)
    end
  end

  def [](key) = @locals[Ractor.__key(key)]

  def []=(key, value)
    @locals[Ractor.__key(key)] = value
  end

  def name = nil
  def inspect = "#<Ractor:#1 running>"
  alias to_s inspect

  def self.make_shareable(object, copy: false)
    object = Marshal.load(Marshal.dump(object)) if copy && !shareable?(object)
    __walk(object, {}.compare_by_identity, true)
    object
  end

  def self.shareable?(object) = __walk(object, {}.compare_by_identity, false)

  # the builtin methods: a subclass of the program can override them
  FROZEN = Kernel.instance_method(:frozen?)
  EACH = Array.instance_method(:each)
  EACH_PAIR = Hash.instance_method(:each_pair)
  DEFAULT = Hash.instance_method(:default)
  DEFAULT_PROC = Hash.instance_method(:default_proc)
  MEMBERS = Struct.instance_method(:to_a)
  DATA_MEMBERS = Data.instance_method(:to_h)
  RANGE_BEGIN = Range.instance_method(:begin)
  RANGE_END = Range.instance_method(:end)
  IVARS = Kernel.instance_method(:instance_variables)
  IVAR_GET = Kernel.instance_method(:instance_variable_get)
  RECEIVER = Method.instance_method(:receiver)
  private_constant :FROZEN, :EACH, :EACH_PAIR, :DEFAULT, :DEFAULT_PROC, :MEMBERS, :DATA_MEMBERS,
                   :RANGE_BEGIN, :RANGE_END, :IVARS, :IVAR_GET, :RECEIVER

  def self.__walk(object, seen, freeze)
    return true if Module === object || @main.equal?(object) || seen[object]
    if Proc === object
      raise IsolationError, "cannot make a Proc shareable" if freeze
      return false
    end
    return freeze ? __make_method(object) : @methods.key?(object) if Method === object || UnboundMethod === object
    case object
    when Thread, Fiber, Thread::Mutex, Thread::Queue, Thread::SizedQueue, Thread::ConditionVariable,
         ThreadGroup, Binding, Enumerator, Random
      unshareable = true
    end
    if unshareable || (defined?(::Monitor) && ::Monitor === object)
      raise Error, "can not make shareable object for #{object.inspect}" if freeze
      return false
    end
    return false unless freeze || FROZEN.bind_call(object)
    seen[object] = true
    # freeze first, as CRuby: the walk then sees what an overridden freeze builds
    if freeze
      object.freeze
      raise Error, "#freeze does not freeze object correctly" unless FROZEN.bind_call(object)
    end
    case object
    when Array
      EACH.bind_call(object) { |item| return false unless __walk(item, seen, freeze) }
    when Struct
      MEMBERS.bind_call(object).each { |item| return false unless __walk(item, seen, freeze) }
    when Data
      DATA_MEMBERS.bind_call(object).each_value { |item| return false unless __walk(item, seen, freeze) }
    when Range
      return false unless __walk(RANGE_BEGIN.bind_call(object), seen, freeze) &&
                          __walk(RANGE_END.bind_call(object), seen, freeze)
    when Hash
      return false unless __walk(DEFAULT_PROC.bind_call(object) || DEFAULT.bind_call(object), seen, freeze)
      EACH_PAIR.bind_call(object) do |key, value|
        return false unless __walk(key, seen, freeze) && __walk(value, seen, freeze)
      end
    end
    IVARS.bind_call(object).each do |name|
      return false unless __walk(IVAR_GET.bind_call(object, name), seen, freeze)
    end
    true
  end
  private_class_method :__walk

  # The receiver of a Method has to be shareable already.
  def self.__make_method(method)
    return true if @methods.key?(method)
    if Method === method && !shareable?(RECEIVER.bind_call(method))
      raise Error, "can not make shareable object for #{method.inspect} because it refers unshareable objects"
    end
    @methods[method.freeze] = true
  end
  private_class_method :__make_method
end

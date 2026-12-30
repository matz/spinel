# trace_point.rb -- TracePoint. The walker (src/trace.c) calls
# TracePoint.__fire__ for each event that an enabled one asks for.
class TracePoint
  module Walker__
    native_func :mask, [:int], :void, "fx_tp_mask"
    native_func :enter, [], :void, "fx_tp_enter"
    native_func :leave, [], :void, "fx_tp_leave"
  end
  private_constant :Walker__

  # Event bits in src/fluxpinel.h
  EVENTS__ = { call: 8, return: 16, b_call: 256, b_return: 512 }.freeze
  NAMES__ = EVENTS__.invert.freeze
  ABSENT__ = %i[line class end c_call c_return a_call a_return raise thread_begin thread_end fiber_switch script_compiled rescue].freeze
  Event__ = Struct.new(:bit, :path, :lineno, :method_id, :callee_id, :owner, :self, :value, :scope_line, :parameters, :binding)
  private_constant :EVENTS__, :NAMES__, :ABSENT__, :Event__

  @live = []

  class << self
    def new(*events, &blk)
      raise ArgumentError, "must be called with a block" unless blk
      super
    end

    def trace(*events, &blk) = new(*events, &blk).tap(&:enable)

    def allow_reentry
      raise RuntimeError, "No need to allow reentrance." unless @live.any?(&:__inside__)
      raise ArgumentError, "no block given" unless block_given?
      Walker__.leave
      begin
        yield
      ensure
        Walker__.enter
      end
    end

    # the last one enabled runs first, as in CRuby
    def __fire__(*event)
      event = Event__.new(*event)
      @live.reverse_each { |tp| tp.__run__(event) }
    ensure
      Walker__.leave
    end

    def __live__(tp, on)
      @live = on ? @live + [tp] : @live.reject { |t| t.equal?(tp) }
      Walker__.mask(@live.inject(0) { |bits, t| bits | t.__bits__ })
    end
  end

  def initialize(*events, &blk)
    @blk = blk
    @now = {}
    @on = false
    @bits = events.inject(0) do |bits, e|
      raise TypeError, "no implicit conversion of #{e.class} into Symbol" unless Symbol === e || String === e
      e = e.to_sym
      raise NotImplementedError, "TracePoint: Fluxpinel has no event #{e}" if ABSENT__.include?(e)
      bits | EVENTS__.fetch(e) { raise ArgumentError, "unknown event: #{e}" }
    end
    @bits = NAMES__.keys.sum if events.empty?
  end

  def __bits__ = @bits
  def __inside__ = @now.key?(Fiber.current)

  def __run__(event)
    return if @bits & event.bit == 0
    return if @thread && !@thread.equal?(Thread.current)
    return if @target && @target != [event.path, event.scope_line]
    before = @now[Fiber.current]
    begin
      @now[Fiber.current] = event
      @blk.call(self)
    ensure
      before ? @now[Fiber.current] = before : @now.delete(Fiber.current)
    end
  end

  def enable(target: nil, target_line: nil, target_thread: (none = true; nil))
    was = @on
    raise ArgumentError, "can't nest-enable a targeting TracePoint" if was && (target || target_line)
    raise ArgumentError, "only target_line is specified" if target_line && !target
    raise ArgumentError, "target_line is specified, but line event is not specified" if target_line
    if target
      at = target.respond_to?(:source_location) ? target.source_location : nil
      raise ArgumentError, "specified target is not supported" unless at
    end
    unless was
      @target = at && at.first(2)
      @thread = none ? (block_given? && !target ? Thread.current : nil) : target_thread
      @on = true
      TracePoint.__live__(self, true)
    end
    return was unless block_given?
    begin
      yield
    ensure
      __off__ unless was
    end
  end

  def disable
    was = @on
    __off__ if was
    return was unless block_given?
    begin
      yield
    ensure
      if was
        @on = true
        TracePoint.__live__(self, true)
      end
    end
  end

  def __off__
    @on = false
    TracePoint.__live__(self, false)
  end

  def enabled? = @on

  def __event__ = @now[Fiber.current] || raise(RuntimeError, "access from outside")

  def event = NAMES__[__event__.bit]
  def path = __event__.path
  def lineno = __event__.lineno
  def method_id = __event__.method_id
  def callee_id = __event__.callee_id
  def self = __event__.self

  def defined_class = __event__.owner

  def parameters = __event__.parameters
  def binding = __event__.binding
  def return_value = __value__(16 | 512)
  def raised_exception = __value__(0)

  def __value__(bits)
    event = __event__
    raise RuntimeError, "not supported by this event" if event.bit & bits == 0
    event.value
  end

  def inspect
    event = @now[Fiber.current]
    return "#<TracePoint:#{@on ? "enabled" : "disabled"}>" unless event
    name = NAMES__[event.bit]
    at = "#{event.path}:#{event.lineno}"
    case name
    when :call, :return then "#<TracePoint:#{name} '#{event.method_id}' #{at}>"
    else "#<TracePoint:#{name} #{at}>"
    end
  end

  private :__off__, :__event__, :__value__
end

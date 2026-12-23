# What a program's own subclass of Queue or SizedQueue inherits: the parser
# splices the file when the program subclasses one of the two, and the
# compiler puts Spinel__Queue or Spinel__SizedQueue between that class and its
# builtin (lr_super_at). An instance is an object of the program's that
# holds a plain queue, whose locking and waiting are the runtime's. The two
# classes are hidden from #superclass and #ancestors. enq, <<, shift and deq
# do not go through a subclass's own push or pop, as CRuby's do not.
class Spinel__Queue < Queue
  def initialize(items = (none = true; nil))
    raise TypeError, "can't convert #{items.class} into Array" unless items.respond_to?(:to_a)
    closed = @__sp_q ? @__sp_q.closed? : @__sp_closed
    @__sp_q = none ? ::Queue.new : ::Queue.new(items)
    @__sp_q.close if closed
    self
  end

  def push(object)
    (@__sp_q || raise(@__sp_closed ? ClosedQueueError.new("queue closed") : TypeError.new("#{inspect} not initialized"))).push(object)
    self
  end
  alias enq push
  alias << push

  def pop(non_block = false, timeout: nil)
    @__sp_q || raise(TypeError, "#{inspect} not initialized")
    raise ArgumentError, "can't set a timeout if non_block is enabled" if non_block && timeout
    return @__sp_q.pop(timeout: timeout) unless timeout.nil? || (non_block && @__sp_q.empty?)
    non_block ? @__sp_q.pop(true) : @__sp_q.pop
  end
  alias shift pop
  alias deq pop

  def close
    @__sp_q ? @__sp_q.close : (@__sp_closed = true)
    self
  end

  def clear
    (@__sp_q || raise(TypeError, "#{inspect} not initialized")).clear
    self
  end

  def closed? = @__sp_q ? @__sp_q.closed? : @__sp_closed == true
  def empty? = (@__sp_q || raise(TypeError, "#{inspect} not initialized")).empty?
  def size = (@__sp_q || raise(TypeError, "#{inspect} not initialized")).size
  alias length size
  def num_waiting = @__sp_q ? @__sp_q.num_waiting : 0
  def freeze = raise(TypeError, "cannot freeze #{inspect}")
  def dup = raise(NoMethodError, "undefined method 'initialize_copy' for an instance of #{self.class}")
  def clone(freeze: nil) = dup
end

class Spinel__SizedQueue < SizedQueue
  def initialize(max)
    closed = @__sp_q ? @__sp_q.closed? : @__sp_closed
    @__sp_q = ::SizedQueue.new(max)
    @__sp_q.close if closed
    self
  end

  def push(object, non_block = false, timeout: nil)
    @__sp_q || raise(TypeError, "#{inspect} not initialized")
    raise ArgumentError, "can't set a timeout if non_block is enabled" if non_block && timeout
    unless timeout.nil? || (non_block && @__sp_q.size >= @__sp_q.max)
      return @__sp_q.push(object, timeout: timeout) ? self : nil
    end
    non_block ? @__sp_q.push(object, true) : @__sp_q.push(object)
    self
  end
  alias enq push
  alias << push

  def max = @__sp_q ? @__sp_q.max : 0

  def max=(max)
    (@__sp_q || raise(TypeError, "#{inspect} not initialized")).max = max
  end

  def pop(non_block = false, timeout: nil)
    @__sp_q || raise(TypeError, "#{inspect} not initialized")
    raise ArgumentError, "can't set a timeout if non_block is enabled" if non_block && timeout
    return @__sp_q.pop(timeout: timeout) unless timeout.nil? || (non_block && @__sp_q.empty?)
    non_block ? @__sp_q.pop(true) : @__sp_q.pop
  end
  alias shift pop
  alias deq pop

  def close
    @__sp_q ? @__sp_q.close : (@__sp_closed = true)
    self
  end

  def clear
    (@__sp_q || raise(TypeError, "#{inspect} not initialized")).clear
    self
  end

  def closed? = @__sp_q ? @__sp_q.closed? : @__sp_closed == true
  def empty? = (@__sp_q || raise(TypeError, "#{inspect} not initialized")).empty?
  def size = (@__sp_q || raise(TypeError, "#{inspect} not initialized")).size
  alias length size
  def num_waiting = @__sp_q ? @__sp_q.num_waiting : 0
  def freeze = raise(TypeError, "cannot freeze #{inspect}")
  def dup = raise(NoMethodError, "undefined method 'initialize_copy' for an instance of #{self.class}")
  def clone(freeze: nil) = dup
end

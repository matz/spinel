# A dynamic send with a computed method name on a receiver whose type is
# TY_VOID during inference (for example, a getter returning `@logger ||
# default_logger` where `default_logger` always raises and the setter is never
# called, or a receiver method that unconditionally raises).

class AbstractLogSub
  LOG_LEVELS = [:debug, :info, :warn, :error].freeze
  LOG_LEVEL_PREDICATES = LOG_LEVELS.each_with_object({}) { |level, h| h[level] = :"#{level}?" }.freeze

  class << self
    def logger
      @logger || default_logger
    end

    def default_logger
      raise NotImplementedError, "no logger"
    end

    attr_writer :logger
  end

  def logger
    self.class.logger
  end

  def satisfied?(level)
    predicate = LOG_LEVEL_PREDICATES[level]
    return false unless predicate
    logger.public_send(predicate)
  end
end

class DirectRaiseSub
  def initialize(trace)
    @trace = trace
  end

  def logger
    @trace << :recv
    raise NotImplementedError, "direct"
  end

  def call_with_side_effect(level)
    logger.public_send((@trace << :name; :"#{level}?"))
  end
end

class ConcreteLogSub
  LOG_LEVELS = [:debug, :info].freeze
  LOG_LEVEL_PREDICATES = LOG_LEVELS.each_with_object({}) { |level, h| h[level] = :"#{level}?" }.freeze

  class << self
    def logger
      @logger || raise(NotImplementedError)
    end

    attr_writer :logger
  end

  def logger
    self.class.logger
  end

  def satisfied?(level)
    predicate = LOG_LEVEL_PREDICATES[level]
    return false unless predicate
    logger.public_send(predicate)
  end
end

class FakeLogger
  def debug? = false
  def info? = true
end

sub = AbstractLogSub.new
p sub.satisfied?(:unknown)
begin
  sub.satisfied?(:info)
rescue NotImplementedError => e
  p [:abstract, e.message]
end

trace = []
dr = DirectRaiseSub.new(trace)
p(false && dr.call_with_side_effect(:info))
p trace
begin
  dr.call_with_side_effect(:info)
rescue NotImplementedError => e
  p [:direct, trace, e.message]
end

ConcreteLogSub.logger = FakeLogger.new
csub = ConcreteLogSub.new
p [csub.satisfied?(:debug), csub.satisfied?(:info), csub.satisfied?(:other)]

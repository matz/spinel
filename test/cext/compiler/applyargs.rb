require_relative "applyargs"
class Collector
  def collect_args(*args)
    args
  end
end

receiver = Collector.new
p ApplyArgs.invoke(receiver) { [1, 2, 3] }
p ApplyArgs.invoke(receiver) { %w[a b] }
p ApplyArgs.invoke(receiver) { [1.5, 2.5] }
p ApplyArgs.invoke(receiver) { [] }
p ApplyArgs.invoke(receiver) { [1, "two"] }

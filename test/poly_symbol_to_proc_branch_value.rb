# `to_proc` on a boxed value whose Symbol comes only from a branch of a
# Hash value (`k: cond ? :name : proc`) or of a `[]=` store.
class Record
  def nil_ok? = true
  def blank? = false
end

class Validator
  def initialize(options = {}) = @options = options.dup
  def bare(record) = @options[:allow_nil].to_proc.call(record)
end

opt = {allow_nil: ARGV.empty? ? :nil_ok? : ->(x) { false }}
p Validator.new(opt).bare(Record.new)
p Validator.new(allow_nil: ->(x) { 1 }).bare(Record.new)
o2 = {}
o2[:allow_nil] = (ARGV.size > 3 || :blank?)
p Validator.new(o2).bare(Record.new)

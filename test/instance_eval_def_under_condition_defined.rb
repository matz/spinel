class K; end
K.instance_eval do
  def a = 1 if ARGV.any?
  def b = 2
end
p K.respond_to?(:a)
p K.respond_to?(:b)

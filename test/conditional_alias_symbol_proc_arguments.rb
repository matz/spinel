class Source
  def original = 42
  alias pick original
  alias saved pick unless ARGV.empty?

  def second = 43
  alias other second
  alias kept other unless ARGV.empty?
end

x = Source.new
# Asking about saved routes it through the version entry. The other
# alias uses the conditional dispatcher.
p Source.method_defined?(:saved)
begin
  p :saved.to_proc.call(x, 1, flag: 3)
rescue NoMethodError => e
  p [e.name, e.args]
rescue ArgumentError => e
  puts e.message
end
begin
  p proc(&:kept).call(x, 2)
rescue NoMethodError => e
  p [e.name, e.args]
rescue ArgumentError => e
  puts e.message
end

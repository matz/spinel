# spinel: not-cruby -- a block given to an alias of a `...` forwarder reaches Struct#to_h through the bare super, so the member conversion is not taken and the super raises NoMethodError as before, where CRuby answers {x: 2}; what matters is that the block is never dropped for a wrong answer
# An alias of a forwarding method hands the block given to its call on
# through `...` to to_h, though no call of the method's own name has one.
K = Struct.new(:x) do
  def to_h
    super
  end
end

def leaf(obj, ...) = obj.to_h(...)
def entry(...) = leaf(...)
alias entry_alias entry

begin
  p entry_alias(K.new(1)) { |k, v| [k, v + 1] }
rescue NoMethodError => e
  puts "NoMethodError: #{e.message}"
end

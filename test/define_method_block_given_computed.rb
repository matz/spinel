# a definer with a computed name may give the program its own `block_given?`
class K
  [:block_given].each { |n| define_method("#{n}?") { :own } }
  define_method(:probe) { block_given? }
end
p K.new.probe

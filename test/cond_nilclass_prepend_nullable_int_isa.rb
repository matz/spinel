# Conditional NilClass prepend must check membership at run time on the nil arm
# of a nullable scalar receiver's is_a?.
module MarkerOn; end
module MarkerOff; end

class NilClass
  prepend MarkerOn if ARGV.empty?
  prepend MarkerOff if ARGV.length == 1
end

def pick_int(flag)
  flag ? 1 : nil
end

def pick_str(flag)
  flag ? "a" : nil
end

p pick_int(false).is_a?(MarkerOn)
p pick_int(true).is_a?(MarkerOn)
p pick_int(false).is_a?(MarkerOff)
p pick_str(false).is_a?(MarkerOn)
p pick_str(true).is_a?(MarkerOn)
p pick_str(false).is_a?(MarkerOff)

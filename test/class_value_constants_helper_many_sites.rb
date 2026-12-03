# Module#constants on a boxed value at several call sites, with and without inherited constants
class Base
  X = 1
end
class Kid < Base
  Y = 2
end
module Mod
  Z = 3
end
class Other
end

VALUES = [Base, Kid, Mod, Other, 42]

def all_of(i) = VALUES[i].constants.sort
def own_of(i) = VALUES[i].constants(false).sort
def again(i) = VALUES[i].constants.size

5.times do |i|
  begin
    p [all_of(i), own_of(i), again(i)]
  rescue NoMethodError => e
    puts "NoMethodError #{e.message[0, 20]}"
  end
end

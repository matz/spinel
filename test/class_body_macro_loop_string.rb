# A class method defines methods in a loop, and calls left as written there read
# a String made before the loop, another local, or both
class Said
  def self.make(*names)
    s = "#{names.size}!"
    k = 3
    names.each do |n|
      puts s
      define_method(n) { 1 }
      puts k
    end
  end
end
class SaidTwo < Said
  make :sa, :sb
end
p SaidTwo.new.sa, SaidTwo.new.sb

class Kept
  def self.log = (@@log ||= [])
  def self.make(*names)
    s = "#{names.size}!"
    names.each do |n|
      log << s
      define_method(n) { 1 }
      log << n
      s << "+"
    end
  end
end
class KeptTwo < Kept
  make :ka, :kb
end
p KeptTwo.new.kb, Kept.log, Kept.log[0].equal?(Kept.log[2])

class Stamp < Time; end
[Time, Stamp].each do |k|
  p k.at(0).class
end
[Time, Stamp].each { |k| p k.now.class }
def mk(k) = k.at(0)
p mk(Stamp).class

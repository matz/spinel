class Stamp; def self.at(x) = "stamp#{x}"; end
class Stamp2; def self.at(x) = "stamp2#{x}"; end
p [Stamp, Stamp2].map { |k| k.at(1) }
p [Stamp, Time].map { |k| k.at(1).class }
p [Time, Integer].map { |k| (k.at(0).class rescue $!.class) }

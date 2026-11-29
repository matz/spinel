# A super in a method an open history's else arm may reach keeps the last
# version at that super only: plain calls on chains that hold the super's
# target, and other methods' supers into it, still meet the version their
# point in the program holds.

module Left; end
module Right; end
module Mid; end
class Base; include Right; end
class MidC < Base; include Mid; end
class Host < MidC; include Left; end
class Other < Base; end
class Solo < Base; def chosen = [:solo, (super rescue $!.class)]; end
begin
  raise "skip" if ARGV.size < 3
  z = [(module Left; def chosen = 1; end; 0)]
rescue
end
p [(Other.new.chosen rescue $!.class), (Base.new.chosen rescue $!.class), (MidC.new.chosen rescue $!.class)]
p((Solo.new.chosen rescue $!.class))
module Mid; def chosen = [:mid, (super rescue $!.class)]; end
p((Other.new.chosen rescue $!.class))
module Right; def chosen = 2; end
p [Other.new.chosen, MidC.new.chosen, Host.new.chosen], Solo.new.chosen

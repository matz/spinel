# self.new in a proc or lambda a class body keeps: self is the object it runs on.
class Other; end
class Maker
  MAKERS = [proc { self.new }, lambda { |*| self.new }, ->(*) { self.new }, Proc.new { self.new }]
  PR = proc { self.new }
  OWN = -> { [self.new, 1] }
end
Maker::MAKERS.each { |m| p Other.instance_exec(&m).class }
p Maker::OWN.call[0].class
p Other.class_eval(&Maker::PR).class, Maker::PR.call.class

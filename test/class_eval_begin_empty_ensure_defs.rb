# A def wrapped in `begin ... ensure ... end` whose ensure runs nothing, in
# a class_eval block, defines the method as one written there does.
String.class_eval do
  begin
    def hi = "hi"
  ensure
  end
end
p "a".hi

x = Symbol.class_eval do
  begin
    def ho = "ho"
  ensure
    nil
  end
end
p x, :a.ho

class C; end
C.class_eval do
  begin
    def hu = "hu"
  ensure
  end
end
p C.new.hu

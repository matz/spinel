# a yield in a class body is a SyntaxError, except in a branch that CRuby leaves out
def run(source)
  eval(source)
  "ok"
rescue SyntaxError
  "SyntaxError"
rescue NameError
  "NameError"
end
literals = %w[false nil true 1 1.5 :a 1r 2i __LINE__ __ENCODING__ x [] self ->{}]
forms = ["%s", "(%s)", "((%s))", "begin; %s; end", "(1; %s)", "(nil; %s)", "(p; %s)", "!%s", "not(%s)"]
sides = %w[false nil true 1 x (false) (nil) (true)]
conditions = literals.product(forms).map { |l, f| f % l } + ["()", "begin; end", '"s"']
%w[and && or ||].each { |o| sides.product(sides) { |a, b| conditions << "#{a} #{o} #{b}" << "(#{a} #{o} #{b})" } }
conditions.each do |c|
  puts "#{c}: " + [
    "class CY; yield if #{c}; end", "class CY; yield unless #{c}; end", "class CY; if #{c} then 1 else yield end; end",
    "class CY; unless #{c} then 1 else yield end; end", "class CY; if false then 1 elsif #{c} then yield end; end",
  ].map { |s| run(s) }.join(" ")
end
puts run("class CY; (false) ? yield : 1; end"), run("class CY; (nil) ? yield : 1; end"), run("class CY; (1) ? 1 : yield; end")
# a yield in the condition
["if (yield; false) then 1 end", "if -> { yield } then 1 end", "if false && -> { yield } then 1 end", "if (-> { yield }) then 1 end",
 "while false; yield; end", "if yield then 1 end", "if false then class CZ; yield; end end"].each { |s| puts "#{s}: #{run("class CY; #{s}; end")}" }
# nothing of a refused source runs
begin
  eval("class CY\n  yield if (p 1; false)\n  puts :done\nend\n")
rescue SyntaxError => e
  p e.class
end
begin
  eval("class CY\n  yield if (false and true)\n  puts :done\nend\n")
rescue SyntaxError => e
  p e.class
end

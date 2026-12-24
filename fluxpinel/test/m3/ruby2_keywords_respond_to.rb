# respond_to? of a class or module for the private methods of Module, and Proc#ruby2_keywords
class B
  p respond_to?(:ruby2_keywords, true), respond_to?(:ruby2_keywords), respond_to?(:define_method, true), respond_to?(:module_function, true), respond_to?(:refine, true), respond_to?(:remove_const, true), respond_to?(:include, true), respond_to?(:private, true), respond_to?(:inherited, true), respond_to?(:method_added, true), respond_to?(:const_added, true), respond_to?(:puts, true), respond_to?(:nope, true)
  def use(*args) = opts(*args)
  def opts(**o) = p(o)
  ruby2_keywords(:use) if respond_to?(:ruby2_keywords, true)
end
B.new.use(a: 1)
module M; p respond_to?(:ruby2_keywords, true), respond_to?(:module_function, true), respond_to?(:refine, true), respond_to?(:inherited, true); end
p Object.respond_to?(:ruby2_keywords, true), String.respond_to?(:ruby2_keywords, true), B.new.respond_to?(:ruby2_keywords, true), respond_to?(:ruby2_keywords, true), Class.new.respond_to?(:remove_const, true)
f = proc { |*a| Hash.ruby2_keywords_hash?(a.last) }
p f.respond_to?(:ruby2_keywords), f.call(k: 1), f.ruby2_keywords.equal?(f), f.call(k: 1), f.call({ k: 1 })
g = ->(*a) { h(*a) }; def h(*a, **k) = [a, k]
p g.(1, k: 2); g.ruby2_keywords; p g.(1, k: 2)
$VERBOSE = nil; p proc { |a| }.ruby2_keywords.class
p respond_to?(:define_method, true), respond_to?(:include, true), Object.new.respond_to?(:include, true)

# the flag is for each Proc of the block
def flag_proc = proc { |*a| Hash.ruby2_keywords_hash?(a.last) }
flagged = flag_proc
other = flag_proc
p other.call(k: 1)
flagged.ruby2_keywords
p flagged.call(k: 1), other.call(k: 1), proc { |*a| Hash.ruby2_keywords_hash?(a.last) }.call(k: 1)

# two evals of one text are two blocks
2.times do |i|
  pr = eval("proc { |*a| Hash.ruby2_keywords_hash?(a.last) }")
  pr.ruby2_keywords if i == 0
  p pr.call(k: i)
end

# a Proc of an eval: the flag is for the block of one run of the text
def split_kw(*a, **k) = [a, k]
eval("def made = proc { |*a| split_kw(*a) }")
made.ruby2_keywords
p made.call(k: 1)
["proc { |*a| split_kw(*a) }", "->(*a) { split_kw(*a) }"].each do |text|
  procs = 2.times.map { eval(text) }
  procs[1].ruby2_keywords
  p procs.map { |pr| pr.call(k: 1) }
end

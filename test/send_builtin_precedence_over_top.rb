def inspect = "top_inspect"
def to_s = "top_to_s"
def to_i = 999
def custom_top = "custom_top"

p [:nil_inspect, nil.send(:inspect)]
p [:nil_to_s, nil.send(:to_s)]
p [:nil_to_i, nil.send(:to_i)]
p [:nil_custom, nil.send(:custom_top)]

p [:true_inspect, true.send(:inspect)]
p [:false_inspect, false.send(:inspect)]
p [:true_to_s, true.send(:to_s)]
p [:false_to_s, false.send(:to_s)]
p [:true_custom, true.send(:custom_top)]

p [:re_inspect, /abc/.send(:inspect)]
p [:re_to_s, /abc/.send(:to_s)]
p [:re_custom, /abc/.send(:custom_top)]

p [:rat_inspect, Rational(1, 2).send(:inspect)]
p [:rat_to_i, Rational(5, 2).send(:to_i)]
p [:cmp_inspect, Complex(1, 2).send(:inspect)]
p [:exc_inspect, StandardError.new("boom").send(:inspect)]

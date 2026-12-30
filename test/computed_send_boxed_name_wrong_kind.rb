# A name known only at run time reaches every method that takes the call: a String's partition given a pattern of
# another class only raises, beside the Array the same name answers, and zip binds its row to a parameter that holds
# an Array.
rs = [[1, 2]]
def l(x) = x
def try = (yield rescue [$!.class, $!.message])
%w[partition zip].each do |n|
  [proc { |*x| p [:p, *x]; true }].each do |t|
    p try { rs[0].send("#{n}", *l([[4]]), &t) }
  end
end
["ab", [1, 2]].each { |x| p try { x.send("#{:partition}", *l([4])) } }

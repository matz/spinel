# A method a subclass undefines is gone for the parent's own calls on self too.
class A
  def m = 1
  def add(x, y = 2) = x + y
  def pair; yield 1, 2; end
  def call_self = self.m
  def call_bare = m
  def call_send = send(:m)
  def call_add = add(3)
  def call_pair = pair { |a, b| a + b }
  def call_block = [1].map { |v| self.m + v }
end
class B < A
  undef_method :m
  undef add
  undef_method "pair"
end
class C < B
  def m = 10
end
class E < A
  def m = 5
end
class F < E
  undef_method :m
end
class G < A
  undef_method :m
  def method_missing(name, *) = "missing #{name}"
  def respond_to_missing?(*) = true
end

def try
  p yield
rescue NameError => e
  puts "#{e.class}: #{e.message}"
end

[A, B, C, E, F].each do |k|
  puts k
  o = k.new
  try { o.call_self }
  try { o.call_bare }
  try { o.call_send }
  try { o.call_add }
  try { o.call_pair }
  try { o.call_block }
end
try { G.new.call_self }
try { G.new.call_bare }

# defined again after the undef
b = B.new
class B; def m = 7; end
try { b.call_self }
try { b.call_bare }

# a method made on one object
f = F.new
def f.m = 8
try { f.call_self }
try { F.new.call_self }

# a parameter that holds an object of either class
def ask(o) = o.m
try { ask(A.new) }
try { ask(F.new) }

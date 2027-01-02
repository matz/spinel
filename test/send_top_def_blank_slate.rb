# spinel: gc-stress
# A top-level def is a method of Object: a subclass of BasicObject lacks it, and
# lacks send too.
class Own
  def probe(*a) = [:own, a]
end
class Blank < BasicObject; end
class Below < Blank
  def other = 1
end
class Has < BasicObject
  def probe(*a) = [:has, a]
end
class Missing < BasicObject
  def method_missing(name, *a) = [:missing, name, a]
end

def probe(*a) = [:top, a]

def try
  p yield
rescue NoMethodError => e
  puts e.message
end
def forward(r, a, &block) = r.__send__(:probe, a, &block)
def breaking(r) = r.__send__(:probe) { break 1 }

[Own.new, Object.new, 3, nil, Blank.new, Below.new, Has.new, Missing.new].each do |r|
  try { r.__send__(:probe) }
  try { r.__send__(:probe, 1) { 2 } }
  try { forward(r, 3) }
  try { forward(r, 4) { 5 } }
  try { breaking(r) }
end
[Own.new, 3, Blank.new, Below.new].each do |r|
  try { r.send(:probe, 1) }
  try { r.send(:probe, 1) { 2 } }
end

# a receiver of a known class
b = Blank.new
try { b.__send__(:probe) }
try { b.__send__(:probe) { 1 } }
try { b.send(:probe) }
try { 3.send(:probe) { 1 } }

# the receiver and the arguments run once
i = 0
[3, b].each { |r| try { (i += 1; r).__send__(:probe, (i += 10)) } }
p i

# A receiverless call in an instance_eval or instance_exec block is the receiver's where the builtin's method runs the
# block, whatever a builtin class overrides; an override that yields runs it on the block's own self
class User
  def who = :user
end
class StandardError
  def instance_eval(*a) = [:yield, yield(a.size)]
  def instance_exec(*a, &b) = [:block, b.nil?]
end
class Hash
  def instance_eval(*a) = [:yield, yield(7)]
  def instance_exec(*a) = [:yield, yield(*a)]
end
def who = :main
class Host
  def who = :host
  def ev(v) = v.instance_eval { who }
  def ex(v) = v.instance_exec(1) { |x| [x, self.who] }
  def unknown(v) = v.instance_eval { nowhere }
  def unknown_call(v) = v.instance_exec(1) { |x| nowhere(x) }
end

def try
  p yield
rescue NameError => e
  puts "#{e.class}: #{e.message}"
end

[User.new, "s", 3, nil, RuntimeError.new("e"), { a: 1 }].each do |v|
  try { v.instance_eval { who } }
  try { v.instance_exec(1) { |x| [x, who] } }
  try { Host.new.ev(v) }
  try { Host.new.ex(v) }
  try { v.instance_eval { nowhere } }
  try { v.instance_exec(1) { |x| nowhere(x) } }
  try { Host.new.unknown(v) }
  try { Host.new.unknown_call(v) }
end
["s", { a: 1 }].each do |v|
  begin
    v.instance_eval { nowhere }
  rescue NameError => e
    puts "#{e.class}: #{e.message}"
  end
end

# a name that nothing has, called with parentheses in the block of an override, is missing on the block's own self
try { { a: 1 }.instance_exec(2) { nowhere() } }
try { { a: 1 }.instance_eval { nowhere() } }

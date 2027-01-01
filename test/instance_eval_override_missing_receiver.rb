# The receiver of the NameError for a name nothing has is the value the block runs on, also where an override of another
# class hands the block on
class String
  def instance_eval(&b) = [:str, 5.instance_exec(&b)]
end
def who(v) = v.instance_eval { [self, nowhere] }
["s", 7, :q].each do |v|
  who(v)
rescue NameError => e
  p e.receiver, e.class
end
["s", 7].each do |v|
  v.instance_eval { [self, nowhere(1)] }
rescue NameError => e
  p e.receiver, e.class
end

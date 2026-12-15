# A define_method in a file that is not the main file, in a block of a
# class body: the locals of the block go to the interpreter with each
# call.
class Fields
  KINDS = ARGV.empty? ? %w[id name] : ARGV
  KINDS.each_with_index do |kind, at|
    define_method("#{kind}_field") { "#{kind}:#{at}:#{File.basename(__FILE__)}" }
  end

  def self.list = KINDS

  # the class is the self of each call, and the interpreter does not use
  # this method to run the call
  def self.instance_eval(*) = raise("not for the interpreter")
end

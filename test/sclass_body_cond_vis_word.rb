# A visibility word under an `if` the run decides, in a `class << self`
# body, acts on the class side: the method the body defines is found, and
# a name no class method has raises NameError for the singleton class.
class R
  class << self
    def saved = 3
    private :saved if ARGV.empty?
    begin
      private :nothere if ARGV.empty?
    rescue NameError => e
      puts e.message
    end
  end
end
module M
  class << self
    def mm = 1
    private :mm if ARGV.empty?
  end
end
puts "loaded"
[-> { R.saved }, -> { M.mm }].each do |f|
  p f.call
rescue NoMethodError => e
  puts e.message
end

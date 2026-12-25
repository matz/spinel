class K; end
def pick(n) = ARGV.empty? ? n : :x
p "hi".respond_to?(pick(:shout)), K.new.respond_to?(pick(:kk))
def first_version
  String.class_eval do
    def shout = upcase + "!"
  end
  K.class_eval { def kk = 1 }
end
def second = (def tt = 1)
p 1.respond_to?(pick(:tt))

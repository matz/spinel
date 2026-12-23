# Once Module or Class undefines const_added, no singleton class has it to
# undefine.

def attempt
  yield
  p :accepted
rescue NameError => e
  p e.message.sub(/for (module|class)/, "for")
end

class K; end
module N; end
class Module
  undef const_added
end
attempt { class << K; undef const_added; end }
attempt { N.singleton_class.send(:undef_method, :const_added) }

class Object; def e; end; end
def e; end
p Object.method_defined?(:e), Object.private_method_defined?(:e)
class Object; protected def k; end; end
def k; end
p Object.method_defined?(:k), Object.private_method_defined?(:k)

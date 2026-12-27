# Object.const_get and Object.const_defined? of a String made at run time
# that starts with `::`: the path is read from the top, as CRuby reads it. A
# path with a name missing is no constant's, and a Symbol is a name, never a
# path.
module CgpKit
  LIMIT = 3
  module Paint
    class Oil
      def name = "oil"
    end
  end
end

def find(path)
  Object.const_get(path)
rescue NameError => e
  "#{e.class}: #{e.message}"
end

def tell(path)
  Object.const_defined?(path)
rescue NameError => e
  "#{e.class}: #{e.message}"
end

kind = ARGV.empty? ? "Oil" : "Ink"
p find("::CgpKit::Paint::#{kind}")
p find("::CgpKit::Paint::#{kind}").new.name
p find("CgpKit::Paint::#{kind}")
p find("::#{CgpKit.name}")
p find("::CgpKit::#{"limit".upcase}")
p find("::Cgp#{kind}")
p find("::#{kind.downcase}")
p find("::::#{CgpKit.name}")
p find("::#{CgpKit.name}::")
p find("::" + kind[0, 0])
[["::", "CgpKit"], ["::CgpKit::", "Paint"], ["::Cgp", "Gone"]].each { |a, b| p tell(a + b) }
[:CgpKit, "::CgpKit", "::CgpKit::Paint", :"::CgpKit"].each { |n| p find(n) }

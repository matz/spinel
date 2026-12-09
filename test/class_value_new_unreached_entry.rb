# A `new` on a Class value has an arm for each class it may hold, and the
# arm calls the initialize version entry of the call's count. A class the
# call cannot build (Model here: the reach walk said no) kept its arm, which
# named an entry no reachable site asked for: unnumbered, it took the name of
# Model's first entry, of another count, and the C did not compile. Both
# forms: a boxed receiver (klass) and a Class one (the conditional).
module Loc
  class Generic
    def initialize(scheme, userinfo, host, port, path, query, fragment)
      @parser = nil
      @scheme = scheme.nil? ? nil : scheme.downcase
    end
    def parser=(v)
      @parser = v
    end
    def coerce(oth)
      [Loc.parse(oth), self]
    end
  end
  class HTTP < Generic
  end
  class HTTPS < HTTP
  end
  class FTP < Generic
    def initialize(scheme, userinfo, host, port, path, query, fragment)
      if ti
        rel = rel[0, ti]
      end
    end
  end
  class WS < Generic
  end
  class WSS < WS
  end
  class MailTo < Generic
  end
  class LDAP < Generic
  end
  class LDAPS < LDAP
  end
  SCHEMES = {
    "WS" => WS, "WSS" => WSS, "HTTP" => HTTP, "HTTPS" => HTTPS, "LDAP" => LDAP,
    "FTP" => FTP, "FILE" => File, "LDAPS" => LDAPS, "MAILTO" => MailTo,
  }
  def self.scheme_class(scheme, default = Generic)
  end
  def self.for(scheme, userinfo = nil, host = nil, port = nil, registry = nil, path = nil, opaque = nil, query = nil, fragment = nil, parser = nil, default: Generic)
    klass = scheme_class(scheme, default)
    u = klass.new(s, userinfo, host, pn, path, query, fragment)
    u.parser = parser unless parser.nil? || parser.equal?(PARSER)
  end
  def self.from_split(parts, parser = nil)
    self.for(parts[0], parts[1], parts[2], parts[3], parts[4], parts[5], parts[6], parts[7], parts[8], parser)
  end
  class Parser
    def parse(uri)
      Loc.from_split(split(uri), self)
    end
  end
  def self.parse(uri)
    PARSER.parse(uri)
  end
  def self.pinned(flag)
    (flag ? FTP : Generic).new("http", nil, "h", 80, "/", nil, nil)
  end
end

class Base
  def initialize(_attrs = {})
  end
end

class Conn
  def initialize(host, port, proxy)
  end
end

REG = []

def remember(x)
  REG << x.class
end

def pick(code)
Conn
end

def build(code)
  pick(code).new("example.com", 443, nil)
end

def make_model
  Model.new
end

class Model < Base
  p make_model.class
  p build("1").class

  def initialize(attrs = {})
  end
end

remember(Conn.new("a", 1, nil))
p Loc.pinned(false).class

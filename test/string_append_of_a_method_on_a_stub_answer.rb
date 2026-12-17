# `host << stub(...).join(".")`, where stub only raises: the join on what
# the stub answers is run for its effect, a nil sp_RbVal, and the String
# slot takes it through its check (raising for the nil, as CRuby does)
# where it was passed on raw and the C did not compile.
class URL
  def self.extract_subdomains_from(host, tld_length)
    raise NotImplementedError, "stubbed #{host} #{tld_length}"
  end

  def self.build(subdomain, host)
    out = +""
    if subdomain
      out << extract_subdomains_from(host, 1).join(".")
    else
      out << host
    end
    out
  end
end

p URL.build(false, "example.com")
begin
  URL.build(true, "a.example.com")
rescue NotImplementedError => e
  p e.message
end
begin
  +"" << nil
rescue TypeError => e
  p e.message
end

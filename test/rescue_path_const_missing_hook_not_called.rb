module M2; def self.const_missing(n) = (n == :Boom ? StandardError : super); end
begin
  begin; raise StandardError; rescue M2::Boom; p :rescued_by_hook_class; end
rescue => e
  p [:escaped, e.class]
end

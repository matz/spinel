# A Method object of a package's native_func has no compiled function to
# bind, as a builtin module's has none. Its module is a user module, so it
# took the user method path and bound the Method to Object: the call answered
# nil, or raised NoMethodError for the function on an Object (#7554). It is
# refused at the call, naming it.
require "cgi"
h = { "a" => "<b>" }
p h.transform_values(&CGI::Native.method(:html_escape))

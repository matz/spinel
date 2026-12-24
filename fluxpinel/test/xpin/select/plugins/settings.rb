# The interpreter runs this file. It calls the methods that the calls on
# the singleton classes of the program made.
p Config.title, Config.title?, Site.title
p Site.port, Site.port?, Site.debug, Site.debug?
p Site.tags, Site.limits["posts"]
site = Site.new
p site.settings.port, site.settings.title
p Config.respond_to?(:port), Site.respond_to?(:port)

# Kernel#gem finds a gem whose directory is on $LOAD_PATH, and the sqlite3 package of Fluxpinel
def t(name) = p([name, gem(name)])
$LOAD_PATH << "/opt/none/gems/zz-tool-1.2.3/lib" << "/opt/none/gems/zz-2.0.0-arm64-darwin/lib" << "/opt/none/zq-1.0/lib"
t("zz-tool"); t("zz-tool"); t("zz"); t("sqlite3")
["zz-t", "zq", "z", "1.2.3", ""].each do |name|
  gem name
  p [name, :found]
rescue LoadError => e
  p [name, e.class]
end

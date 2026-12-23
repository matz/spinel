class Object; def zed = 'oz'; end
class BO5 < BasicObject; def zed = super; end
begin; p BO5.new.zed; rescue NoMethodError => e; puts 'NoMethodError'; end

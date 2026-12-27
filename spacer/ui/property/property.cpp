#include "property.h"

using namespace Property;

const Type Type::Template  = CoreType::Template;
const Type Type::Mesh      = CoreType::Mesh;
const Type Type::String    = CoreType::String;
const Type Type::Item      = {CoreType::String,InputType::Item};
const Type Type::Sound     = {CoreType::String,InputType::Sound};

const Type Type::Function  = {CoreType::String,InputType::Function};
const Type Type::Trigger   = {CoreType::String,InputType::Trigger};

const Type Type::Texture    = CoreType::Texture;
const Type Type::Bool1      = {CoreType::Vec1,InputType::Bool};
const Type Type::Int1       = {CoreType::Vec1,InputType::Int};

const Type Type::iVec1      = {CoreType::Vec1,InputType::Int};
const Type Type::iVec2      = {CoreType::Vec2,InputType::Int};
const Type Type::iVec3      = {CoreType::Vec3,InputType::Int};
const Type Type::iVec4      = {CoreType::Vec4,InputType::Int};

const Type Type::Vec1       = CoreType::Vec1;
const Type Type::Vec2       = CoreType::Vec2;
const Type Type::Vec3       = CoreType::Vec3;
const Type Type::Vec4       = CoreType::Vec4;

const Type Type::Enum       = {CoreType::Vec1,InputType::Enum};
const Type Type::EnumSegmented = {CoreType::Vec1,InputType::EnumSegmented};
const Type Type::Color      = CoreType::Vec3;
const Type Type::ColorList  = CoreType::ColorList;
const Type Type::RangeScale = CoreType::RangeScale;
const Type Type::TriggerList = CoreType::TriggerList;
const Type Type::Percentage = {CoreType::Vec1,InputType::Percentage};

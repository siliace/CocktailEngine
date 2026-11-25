#version 450

struct InstanceTransformationInfo
{
	mat4 modelMatrix;
	mat3 normalMatrix;
};

layout (location = 0) in vec3 ck_VertexPosition;
layout (location = 0) out vec3 worldPosition;

layout (set = 1, binding = 0) uniform CameraInfo {
	mat4 viewProjection;
	vec3 viewDirection;
} cameraInfo;

layout (set = 3, binding = 0) readonly buffer InstancingInfo {
	InstanceTransformationInfo transformations[];
} instances;

layout (push_constant) uniform VertexInfo {
	mat4 modelMatrix;
	mat3 normalMatrix;
} vertexInfo;

layout (constant_id = 0) const bool USE_VULKAN_COORDINATE_SYSTEM = true;

void main()
{
	vec4 world = instances.transformations[gl_InstanceIndex].modelMatrix * vertexInfo.modelMatrix * vec4(ck_VertexPosition, 1.f);
	worldPosition = world.xyz;

	gl_Position = cameraInfo.viewProjection * world;

	if (USE_VULKAN_COORDINATE_SYSTEM)
	{
		gl_Position.y = -gl_Position.y;
		gl_Position.z = (gl_Position.z + gl_Position.w) / 2.0;
	}
}
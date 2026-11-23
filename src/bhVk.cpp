#include <vector>
#include <SDL3/SDL_assert.h>
#include <SDL3/SDL_vulkan.h>

#ifdef SDL_PLATFORM_WINDOWS
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <vulkan/vulkan_win32.h>
#endif

#include <imgui.h>
#include <backends/imgui_impl_sdl3.h>
#include <backends/imgui_impl_vulkan.h>

#include "bhDefines.hpp"
#include "bhVk.hpp"
#include "bhVkPipeline.hpp"
#include "bhMesh.hpp"
#include "bhUtil.hpp"
//#include "bhPlatform.hpp"
#include "bhLog.hpp"

// #include <ktx.h>
// #include <ktxvulkan.h>

static_assert(VK_VERSION_1_3);

namespace bhVk
{
	static constexpr uint32_t BH_VK_API_VERSION = VK_API_VERSION_1_3;

	static VkInstance g_instance { VK_NULL_HANDLE };

	////////////////////////////////////////////////////////////////////////////////
	static inline bool Chk(VkResult result)
	{
		if (result != VK_SUCCESS)
		{
			bhLog::Message(bhLog::LOG_CATEGORY_ERROR, bhLog::LOG_PRIORITY_ERROR, "Vulkan call returned %d", result);
			SDL_assert(false);
			return false;
		}
		return true;
	}

	////////////////////////////////////////////////////////////////////////////////
	struct RankedPhysicalDevice
	{
		PhysicalDevice device;
		uint32_t rank{ 0 };
	};

	////////////////////////////////////////////////////////////////////////////////
	static std::vector<VkDescriptorImageInfo> g_textureDescriptors;

	int CompareRankedDevice(const void* a, const void* b)
	{
		RankedPhysicalDevice* rda = (RankedPhysicalDevice*)a;
		RankedPhysicalDevice* rdb = (RankedPhysicalDevice*)b;

		if (rda->rank > rdb->rank) return -1;
		else if (rda->rank < rdb->rank) return 1;
		return 0;
	}

	RankedPhysicalDevice GetRankedDevice(VkPhysicalDevice device)
	{
		uint32_t rank = 0;

		VkPhysicalDeviceProperties props; //VkPhysicalDeviceProperties2
		vkGetPhysicalDeviceProperties(device, &props); //vkGetPhysicalDeviceProperties2

		//VkPhysicalDeviceFeatures features; //VkPhysicalDeviceFeatures2
		//vkGetPhysicalDeviceFeatures(currDevice, &features); //vkGetPhysicalDeviceFeatures2

		switch (props.deviceType)
		{
			case VkPhysicalDeviceType::VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
			{
				rank += 40;
				break;
			}
			case VkPhysicalDeviceType::VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
			{
				rank += 30;
				break;
			}
			case VkPhysicalDeviceType::VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:
			{
				rank += 20;
				break;
			}
			case VkPhysicalDeviceType::VK_PHYSICAL_DEVICE_TYPE_CPU:
			{
				rank += 10;
				break;
			}
			case VkPhysicalDeviceType::VK_PHYSICAL_DEVICE_TYPE_OTHER:
			default:
			{
				break;
			}
		}

		uint32_t numQFamilies = 0;
		vkGetPhysicalDeviceQueueFamilyProperties(device, &numQFamilies, nullptr); //vkGetPhysicalDeviceQueueFamilyProperties2

		std::vector<VkQueueFamilyProperties> qFamilyProps(numQFamilies); //VkQueueFamilyProperties2
		vkGetPhysicalDeviceQueueFamilyProperties(device, &numQFamilies, qFamilyProps.data());

		uint32_t preferredQueueFamily = UINT32_MAX;
		for (uint32_t qf = 0; qf < numQFamilies; ++qf)
		{
			if (qFamilyProps[qf].queueFlags & VK_QUEUE_GRAPHICS_BIT)
			{
        if (SDL_Vulkan_GetPresentationSupport(g_instance, device, qf))
        {
          if (preferredQueueFamily == UINT32_MAX)
          {
            preferredQueueFamily = qf;
            continue;
          }
          if (qFamilyProps[qf].queueCount > qFamilyProps[preferredQueueFamily].queueCount)
          {
            preferredQueueFamily = qf;
          }
        }
			}
		}

		if (preferredQueueFamily == UINT32_MAX)
		{
			rank = 0;
		}
		else
		{
			rank += qFamilyProps[preferredQueueFamily].queueCount;
		}

		return { { device, preferredQueueFamily }, rank };
	}

	void EnumInstanceExtensions(const char* layer)
	{
		uint32_t numExtensions = 0;
		if (Chk(vkEnumerateInstanceExtensionProperties(layer, &numExtensions, nullptr)))
		{
			std::vector<VkExtensionProperties> extensionProps(numExtensions);
			if (Chk(vkEnumerateInstanceExtensionProperties(layer, &numExtensions, extensionProps.data())))
			{
        bhLog::Message(bhLog::LOG_CATEGORY_GPU, bhLog::LOG_PRIORITY_INFO, 
          "Vulkan call returned %d", "Instance Extensions - Layer : %s", layer ? layer : "no layer");
				for (const auto& ep : extensionProps)
				{
          bhLog::Message(bhLog::LOG_CATEGORY_GPU, bhLog::LOG_PRIORITY_INFO, ep.extensionName);
				}
			}
		}
	}

	bool CreateInstance()
	{
		if (volkInitialize() != VK_SUCCESS) return false;
		//if (!SDL_Vulkan_LoadLibrary(nullptr)) return false;

		VkApplicationInfo appInfo{ VK_STRUCTURE_TYPE_APPLICATION_INFO };
		{
			appInfo.pApplicationName = "Beholder";
			appInfo.applicationVersion = 1;
			appInfo.pEngineName = "BHEngine";
			appInfo.engineVersion = 1;
			appInfo.apiVersion = BH_VK_API_VERSION;
		}

		VkInstanceCreateInfo instanceCI{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
		{
			instanceCI.pApplicationInfo = &appInfo;
		}

		Uint32 numSdlExtensions = 0;
		auto sdlExtensions = SDL_Vulkan_GetInstanceExtensions(&numSdlExtensions);
    
    std::vector<const char*> instExtensions;
    instExtensions.reserve(numSdlExtensions + 1); // TODO: Update this accordingly, for other extensions beyond SDL
    for (Uint32 eIdx = 0; eIdx < numSdlExtensions; ++eIdx)
    {
      instExtensions.push_back(sdlExtensions[eIdx]);
    }
    //instExtensions.push_back();

		instanceCI.enabledExtensionCount = static_cast<uint32_t>(instExtensions.size());
		instanceCI.ppEnabledExtensionNames = instExtensions.data();

		//instanceCI.enabledLayerCount = ;
		//instanceCI.ppEnabledLayerNames = ;

		EnumInstanceExtensions(nullptr);
		if (Chk(vkCreateInstance(&instanceCI, nullptr, &g_instance)))
		{
			volkLoadInstance(g_instance);
			return true;
		}
		return false;
	}

	RenderDevice* CreateRenderDevice(SDL_Window* wnd)
	{
		//vkEnumeratePhysicalDeviceGroups
		uint32_t numPhysDevices = 0;
		if (!Chk(vkEnumeratePhysicalDevices(g_instance, &numPhysDevices, nullptr)))
		{
			// Figure out error?
			return nullptr;
		}

		std::vector<VkPhysicalDevice> physDevices(numPhysDevices);
		if (!Chk(vkEnumeratePhysicalDevices(g_instance, &numPhysDevices, physDevices.data())))
		{
			// Figure out error?
			return nullptr;
		}

		std::vector<RankedPhysicalDevice> rankedPhysDevices(numPhysDevices);
		for (uint32_t physDeviceIdx = 0; physDeviceIdx < numPhysDevices; ++physDeviceIdx)
		{
			rankedPhysDevices[physDeviceIdx] = GetRankedDevice(physDevices[physDeviceIdx]);
		}

		SDL_qsort(rankedPhysDevices.data(), numPhysDevices, sizeof(RankedPhysicalDevice), CompareRankedDevice);
		PhysicalDevice& selectPD = rankedPhysDevices[0].device;

		constexpr uint32_t numQueues = 1;
		const float priorities[numQueues]{ 1.0f };

		VkDeviceQueueCreateInfo queueCI{ VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
		queueCI.queueFamilyIndex = selectPD.preferredQueueFamily;
		queueCI.queueCount = numQueues;
		queueCI.pQueuePriorities = priorities;

		VkPhysicalDeviceVulkan11Features device11Features{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES };
		{}

		VkPhysicalDeviceVulkan12Features device12Features{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES };
		{
			device12Features.pNext = &device11Features;
			device12Features.descriptorIndexing = VK_TRUE;
			device12Features.descriptorBindingVariableDescriptorCount = VK_TRUE;
			device12Features.runtimeDescriptorArray = VK_TRUE;
			device12Features.bufferDeviceAddress = VK_TRUE;
		}

		VkPhysicalDeviceVulkan13Features device13Features{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
		{
			device13Features.pNext = &device12Features;
			device13Features.synchronization2 = VK_TRUE;
			device13Features.dynamicRendering = VK_TRUE;
		}

		VkPhysicalDeviceFeatures deviceFeatures = {};
		{
			deviceFeatures.samplerAnisotropy = VK_TRUE;
		}

		constexpr uint32_t numExtensions = 1;
		const char* extensionNames[]{ VK_KHR_SWAPCHAIN_EXTENSION_NAME };

		VkDeviceCreateInfo deviceCI{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
		{
			deviceCI.pNext = &device13Features;
			deviceCI.queueCreateInfoCount = 1;
			deviceCI.pQueueCreateInfos = &queueCI;
			deviceCI.enabledExtensionCount = numExtensions;
			deviceCI.ppEnabledExtensionNames = extensionNames;
			deviceCI.pEnabledFeatures = &deviceFeatures;
		}

		VkDevice newDevice{ VK_NULL_HANDLE };
		if (!Chk(vkCreateDevice(selectPD.device, &deviceCI, nullptr, &newDevice)))
		{
			// Figure out error?
			return nullptr;
		}

		RenderDevice* newRenderDevice = new RenderDevice(selectPD, newDevice, g_instance);
		if (newRenderDevice->Init(wnd))
		{
			return newRenderDevice;
		}
		DestroyRenderDevice(newRenderDevice);
		return nullptr;
	}

	void DestroyRenderDevice(RenderDevice*& rd)
	{
		rd->Destroy();
		delete rd;
		rd = nullptr;
	}

	void DestroyInstance()
	{
		vkDestroyInstance(g_instance, nullptr);
		//SDL_Vulkan_UnloadLibrary();
		volkFinalize();
	}

	////////////////////////////////////////////////////////////////////////////////
	RenderDevice::RenderDevice(const PhysicalDevice& _phDevice, const VkDevice _device, const VkInstance& _instance)
    : phDevice(_phDevice)
		, device(_device)
		//, instance(_instance)
	{}

	bool RenderDevice::Init(SDL_Window* wnd)
	{
		////////////////////////////////////////////////////////////////////////////////
		// Create VMA
		VmaAllocatorCreateInfo allocatorCreateInfo = {};
		{
			allocatorCreateInfo.physicalDevice = phDevice.device;
			allocatorCreateInfo.device = device;
			allocatorCreateInfo.instance = g_instance;
			allocatorCreateInfo.vulkanApiVersion = BH_VK_API_VERSION;
			//allocatorCreateInfo.flags =
			//	VMA_ALLOCATOR_CREATE_EXT_MEMORY_BUDGET_BIT |
			//	VMA_ALLOCATOR_CREATE_EXT_MEMORY_PRIORITY_BIT |
			//	VMA_ALLOCATOR_CREATE_KHR_EXTERNAL_MEMORY_WIN32_BIT;
		}

		VmaVulkanFunctions vulkanFunctions;
		if (!Chk(vmaImportVulkanFunctionsFromVolk(&allocatorCreateInfo, &vulkanFunctions)))
		{
			// Figure out error?
			return false;
		}

		allocatorCreateInfo.pVulkanFunctions = &vulkanFunctions;
		if (!Chk(vmaCreateAllocator(&allocatorCreateInfo, &vmAllocator)))
		{
			// Figure out error?
			return false;
		}

		vkGetDeviceQueue(device, phDevice.preferredQueueFamily, 0, &renderQueue);

		////////////////////////////////////////////////////////////////////////////////
		// Create Command Pool
		VkCommandPoolCreateInfo commandPoolCI{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
		{
			commandPoolCI.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
			commandPoolCI.queueFamilyIndex = phDevice.preferredQueueFamily;
		}
		if (!Chk(vkCreateCommandPool(device, &commandPoolCI, nullptr, &cmdPool)))
		{
			// Figure out error?
			return false;
		}

		// Allocate command buffers
		VkCommandBufferAllocateInfo cmdBufferAI{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
		{
			cmdBufferAI.commandPool = cmdPool;
			cmdBufferAI.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
			cmdBufferAI.commandBufferCount = BH_NUM_FRAMES_IN_FLIGHT;
		}
		if (!Chk(vkAllocateCommandBuffers(device, &cmdBufferAI, cmdBuffers)))
		{
			// Figure out error?
			return false;
		}

		////////////////////////////////////////////////////////////////////////////////
		// Create swapchain
		VkSurfaceKHR wndSurface = VK_NULL_HANDLE;
		if (!SDL_Vulkan_CreateSurface(wnd, g_instance, nullptr, &wndSurface)) return false;

		int ww, wh;
		SDL_GetWindowSize(wnd, &ww, &wh);
		windowSiz = { uint32_t(ww), uint32_t(wh) };

		VkSwapchainCreateInfoKHR swapchainCI{ VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR };
		{
			swapchainCI.surface = wndSurface;
			swapchainCI.minImageCount = BH_NUM_FRAMES_IN_FLIGHT;
			swapchainCI.imageFormat = g_presentImageFormat;
			swapchainCI.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
			swapchainCI.imageExtent = windowSiz;
			swapchainCI.imageArrayLayers = 1;
			swapchainCI.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
			swapchainCI.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
			//swapchainCI.queueFamilyIndexCount = ; //Relevant if not exclusive
			//swapchainCI.pQueueFamilyIndices = ;
			swapchainCI.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
			swapchainCI.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
			swapchainCI.presentMode = VK_PRESENT_MODE_FIFO_KHR;
			//swapchainCI.clipped = ;
			//swapchainCI.oldSwapchain = ;
		}
		if (Chk(vkCreateSwapchainKHR(device, &swapchainCI, nullptr, &swapchain)))
		{
			uint32_t numImages = BH_NUM_FRAMES_IN_FLIGHT;
			if (!Chk(vkGetSwapchainImagesKHR(device, swapchain, &numImages, swapchainImages)))
			{
				return false;
			}
		}

		////////////////////////////////////////////////////////////////////////////////
		// Create framebuffers
		for (uint32_t displayBufIdx = 0; displayBufIdx < BH_NUM_FRAMES_IN_FLIGHT; ++displayBufIdx)
		{
			VkImageViewCreateInfo colorViewCI{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
			{
				colorViewCI.image = swapchainImages[displayBufIdx];
				colorViewCI.viewType = VK_IMAGE_VIEW_TYPE_2D;
				colorViewCI.format = g_presentImageFormat;
				//depthStencilViewCI.components = ; // All-zeroes is identity, so this should work as is (?)
				colorViewCI.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
			}

			vkCreateImageView(device, &colorViewCI, nullptr, &(colorViews[displayBufIdx]));
		}

		VkImageCreateInfo depthStencilImageCI{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
		{
			depthStencilImageCI.imageType = VK_IMAGE_TYPE_2D;
			depthStencilImageCI.format = g_depthStencilFormat;
			depthStencilImageCI.extent = { windowSiz.width, windowSiz.height, 1 };
			depthStencilImageCI.mipLevels = 1;
			depthStencilImageCI.arrayLayers = 1;
			depthStencilImageCI.samples = VK_SAMPLE_COUNT_1_BIT;
			depthStencilImageCI.tiling = VK_IMAGE_TILING_OPTIMAL;
			depthStencilImageCI.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
			depthStencilImageCI.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
			//depthStencilImageCI.queueFamilyIndexCount = 0;
			//depthStencilImageCI.pQueueFamilyIndices = nullptr;
			depthStencilImageCI.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		}
		VmaAllocationCreateInfo allocationCI = {};
		allocationCI.usage = VMA_MEMORY_USAGE_AUTO;

		if (Chk(vmaCreateImage(vmAllocator, &depthStencilImageCI, &allocationCI, &(depthStencilImage.image), &(depthStencilImage.allocation), nullptr)))
		{
			VkImageViewCreateInfo depthStencilViewCI{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
			{
				depthStencilViewCI.image = depthStencilImage.image;
				depthStencilViewCI.viewType = VK_IMAGE_VIEW_TYPE_2D;
				depthStencilViewCI.format = g_depthStencilFormat;
				//depthStencilViewCI.components = ; // All-zeroes is identity, so this should work as is (?)
				depthStencilViewCI.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT, 0, 1, 0, 1 };
			}
			Chk(vkCreateImageView(device, &depthStencilViewCI, nullptr, &depthStencilView));
		}

		//VkImageView attachments[] = { colorViews[displayBufIdx], depthStencilView };

		//VkFramebufferCreateInfo fbCI{ VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO };
		//{
		//	fbCI.renderPass = g_renderPass;
		//	fbCI.attachmentCount = 2;
		//	fbCI.pAttachments = attachments;
		//	fbCI.width = g_windowSize.width;
		//	fbCI.height = g_windowSize.height;
		//	fbCI.layers = 1;
		//}

		//if (vkCreateFramebuffer(device, &fbCI, nullptr, &(g_framebuffers[displayBufIdx].framebuffer)) != VK_SUCCESS)
		//{
		//	return false;
		//}

		////////////////////////////////////////////////////////////////////////////////
		// Create descriptor pool
		VkDescriptorPoolSize descPoolSiz;
		{
			descPoolSiz.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			descPoolSiz.descriptorCount = 2;
		}
		VkDescriptorPoolCreateInfo descPoolCI{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
		{
			descPoolCI.maxSets = 1;
			descPoolCI.poolSizeCount = 1;
			descPoolCI.pPoolSizes = &descPoolSiz;
		}
		if (!Chk(vkCreateDescriptorPool(device, &descPoolCI, nullptr, &descPool)))
		{
			return false;
		}

		////////////////////////////////////////////////////////////////////////////////
		// Create sync objects
		VkSemaphoreCreateInfo semaphoreCI{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
		VkFenceCreateInfo fenceCI{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
		{
			fenceCI.flags = VK_FENCE_CREATE_SIGNALED_BIT;
		}

		bool result = true;
		for (uint32_t i = 0; i < BH_NUM_FRAMES_IN_FLIGHT; ++i)
		{
			result &= (vkCreateSemaphore(device, &semaphoreCI, nullptr, &(semaphoresRenderComplete[i])) == VK_SUCCESS);
			result &= (vkCreateSemaphore(device, &semaphoreCI, nullptr, &(semaphoresImgAcquired[i])) == VK_SUCCESS);
			result &= (vkCreateFence(device, &fenceCI, nullptr, &(drawFences[i])) == VK_SUCCESS);
			if (!result) break;
		}

		return result;
	}

	void RenderDevice::Destroy()
	{
		////////////////////////////////////////////////////////////////////////////////
		// Destroy sync objects
		for (uint32_t i = 0; i < BH_NUM_FRAMES_IN_FLIGHT; ++i)
		{
			vkDestroySemaphore(device, semaphoresRenderComplete[i], nullptr);
			vkDestroySemaphore(device, semaphoresImgAcquired[i], nullptr);
			vkDestroyFence(device, drawFences[i], nullptr);
		}

		////////////////////////////////////////////////////////////////////////////////
		// Destroy descriptor pool
		vkDestroyDescriptorPool(device, descPool, nullptr);

		////////////////////////////////////////////////////////////////////////////////
		// Destroy framebuffers
		vkDestroyImageView(device, depthStencilView, nullptr);
		vmaDestroyImage(vmAllocator, depthStencilImage.image, depthStencilImage.allocation);

		//for (uint32_t colorImgIdx = 0; colorImgIdx < BH_NUM_DISPLAY_BUFFERS; ++colorImgIdx)
		//{
		//	//Framebuffer& currFB = g_framebuffers[displayBufIdx];

		//	vkDestroyImageView(device, colorViews[colorImgIdx], nullptr);
		//	vkDestroyFramebuffer(device, currFB.framebuffer, nullptr);
		//}

		if (vkDeviceWaitIdle(device) == VK_SUCCESS)
		{
			vkFreeCommandBuffers(device, cmdPool, BH_NUM_FRAMES_IN_FLIGHT, cmdBuffers);
			vkDestroySwapchainKHR(device, swapchain, nullptr);
			vkDestroyCommandPool(device, cmdPool, nullptr);
			vmaDestroyAllocator(vmAllocator);
			vkDestroyDevice(device, nullptr);
			device = VK_NULL_HANDLE;
		}
	}

	void RenderDevice::BeginFrame(const GraphicsPipeline& gpl, const bhCamera* cam)
	{
		SDL_assert(cam);

		Chk(vkWaitForFences(device, 1, &(drawFences[frameIdx]), VK_TRUE, UINT64_MAX));
		Chk(vkResetFences(device, 1, &(drawFences[frameIdx])));
		
    Chk(vkAcquireNextImageKHR(device, swapchain, UINT64_MAX, semaphoresImgAcquired[frameIdx], VK_NULL_HANDLE, &imgIdx));

		//ShaderData shaderData;
		//shaderData.viewProj = cam->GetViewProjection();
		//shaderData.model;
		//memcpy(shaderDataBuffers[imgIdx].allocationInfo.pMappedData, &shaderData, sizeof(ShaderData));

		VkCommandBuffer& currCB = cmdBuffers[frameIdx];
		Chk(vkResetCommandBuffer(currCB, 0));
		VkCommandBufferBeginInfo cbBI{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
		{
			cbBI.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
		}
		Chk(vkBeginCommandBuffer(currCB, &cbBI));
    
    ////////////////////////////////////////////////////////////////////////////////
		VkImageMemoryBarrier2 outputBarriers[2] = {};
		{
			outputBarriers[0] = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
			outputBarriers[0].srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
			outputBarriers[0].srcAccessMask = 0;
			outputBarriers[0].dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
			outputBarriers[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
			outputBarriers[0].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
			outputBarriers[0].newLayout = VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL;
			outputBarriers[0].image = swapchainImages[imgIdx];

			outputBarriers[0].subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
			outputBarriers[0].subresourceRange.levelCount = 1;
			outputBarriers[0].subresourceRange.layerCount = 1;


			outputBarriers[1] = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
			outputBarriers[1].srcStageMask = VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
			outputBarriers[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
			outputBarriers[1].dstStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT;
			outputBarriers[1].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
			outputBarriers[1].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
			outputBarriers[1].newLayout = VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL;
			outputBarriers[1].image = depthStencilImage.image;

			outputBarriers[1].subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
			outputBarriers[1].subresourceRange.levelCount = 1;
			outputBarriers[1].subresourceRange.layerCount = 1;
		}

		VkDependencyInfo dependencyInfo{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
		{
			dependencyInfo.imageMemoryBarrierCount = 2;
			dependencyInfo.pImageMemoryBarriers = outputBarriers;
		}
		vkCmdPipelineBarrier2(currCB, &dependencyInfo);
    
    ////////////////////////////////////////////////////////////////////////////////
		VkRenderingAttachmentInfo colorAttachmentInfo{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
		{
			colorAttachmentInfo.imageView = colorViews[imgIdx];
			colorAttachmentInfo.imageLayout = VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL;
			colorAttachmentInfo.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
			colorAttachmentInfo.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
      
			colorAttachmentInfo.clearValue.color = { { 1.0f, 0.0f, 1.0f, 1.0f } };
		}

		VkRenderingAttachmentInfo depthStencilAttachmentInfo{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
		{
			depthStencilAttachmentInfo.imageView = depthStencilView;
			depthStencilAttachmentInfo.imageLayout = VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL;
			depthStencilAttachmentInfo.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
			depthStencilAttachmentInfo.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
      
			depthStencilAttachmentInfo.clearValue.depthStencil.depth = 1.0f;
      depthStencilAttachmentInfo.clearValue.depthStencil.stencil = 0;
		}
    
    VkRenderingInfo renderInfo{ VK_STRUCTURE_TYPE_RENDERING_INFO };
		{
			renderInfo.renderArea.offset = {};
			//renderInfo.renderArea.extent.width = ww;
			//renderInfo.renderArea.extent.height = wh;
			renderInfo.renderArea.extent = windowSiz;
			renderInfo.layerCount = 1;
			renderInfo.colorAttachmentCount = 1;
			renderInfo.pColorAttachments = &colorAttachmentInfo;
			renderInfo.pDepthAttachment = &depthStencilAttachmentInfo;
		}
    
		vkCmdBeginRendering(currCB, &renderInfo);

		VkViewport vp{};
		{
			vp.width = float(windowSiz.width);
			vp.height = float(windowSiz.height);
			vp.minDepth = 0.0f;
			vp.maxDepth = 1.0f;
		}
		vkCmdSetViewport(currCB, 0, 1, &vp);

		VkRect2D scissor{};
		{
			//scissor.extent.width = ww;
			//scissor.extent.height = wh;
			scissor.extent = windowSiz;
		}
		vkCmdSetScissor(currCB, 0, 1, &scissor);

		// gpl.Bind(currCB);
		// VkDeviceSize vOffset{ 0 };
		// gpl.BindDescriptorSet(currCB, ds);
		// vkCmdBindVertexBuffers(currCB, 0, 1, , &vOffset);
		// vkCmdBindIndexBuffer(currCB, , , VK_INDEX_TYPE_UINT16);

		// vkCmdPushConstants(currCB, pll.pl, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(VkDeviceAddress), &(shaderDataBuffers[imgIdx].deviceAddr));

		// vkCmdDrawIndexed(currCB, , 1, 0, 0, 0);
	}

	void RenderDevice::EndFrame()
	{
		VkCommandBuffer& currCB = cmdBuffers[frameIdx];
		vkCmdEndRendering(currCB);

		VkImageMemoryBarrier2 barrierPresent { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
		{
      barrierPresent.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
      barrierPresent.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
      barrierPresent.dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
      barrierPresent.dstAccessMask = 0;
      barrierPresent.oldLayout = VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL;
      barrierPresent.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
      barrierPresent.image = swapchainImages[imgIdx];
      
      barrierPresent.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
      barrierPresent.subresourceRange.levelCount = 1;
      barrierPresent.subresourceRange.layerCount = 1;
		}
    
    VkDependencyInfo dependencyInfo{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
		{
			dependencyInfo.imageMemoryBarrierCount = 1;
			dependencyInfo.pImageMemoryBarriers = &barrierPresent;
		}
		vkCmdPipelineBarrier2(currCB, &dependencyInfo);
    
		vkEndCommandBuffer(currCB);

		//VkPipelineStageFlags waitStages { VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT };
    
    ////////////////////////////////////////////////////////////////////////////////
    VkSemaphoreSubmitInfo waitSemaphoreInfo { VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO };
    {
      waitSemaphoreInfo.semaphore = semaphoresImgAcquired[frameIdx];
      waitSemaphoreInfo.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    }

    VkCommandBufferSubmitInfo commandBufferSubmitInfo { VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO };
    {
      commandBufferSubmitInfo.commandBuffer = currCB;
    }

    VkSemaphoreSubmitInfo signalSemaphoreInfo { VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO };
    {
      signalSemaphoreInfo.semaphore = semaphoresRenderComplete[imgIdx];
      signalSemaphoreInfo.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    }

		VkSubmitInfo2 submitInfo{ VK_STRUCTURE_TYPE_SUBMIT_INFO_2 };
		{
			submitInfo.waitSemaphoreInfoCount = 1;
			submitInfo.pWaitSemaphoreInfos = &waitSemaphoreInfo;
			submitInfo.commandBufferInfoCount = 1;
			submitInfo.pCommandBufferInfos = &commandBufferSubmitInfo;
			submitInfo.signalSemaphoreInfoCount = 1;
			submitInfo.pSignalSemaphoreInfos = &signalSemaphoreInfo;
		}

		Chk(vkQueueSubmit2(renderQueue, 1, &submitInfo, drawFences[frameIdx]));
    frameIdx = (frameIdx + 1) % BH_NUM_FRAMES_IN_FLIGHT;

    ////////////////////////////////////////////////////////////////////////////////
		VkPresentInfoKHR presentInfo{ VK_STRUCTURE_TYPE_PRESENT_INFO_KHR };
		{
			presentInfo.waitSemaphoreCount = 1;
			presentInfo.pWaitSemaphores = &(semaphoresRenderComplete[imgIdx]);
			presentInfo.swapchainCount = 1;
			presentInfo.pSwapchains = &swapchain;
			presentInfo.pImageIndices = &imgIdx;
		}
		Chk(vkQueuePresentKHR(renderQueue, &presentInfo));
		//++frameCount;
	}

  ////////////////////////////////////////////////////////////////////////////////
	bool RenderDevice::InitImGui(SDL_Window* window)
	{
		IMGUI_CHECKVERSION();
		ImGui::CreateContext();
		//ImGuiIO& io = ImGui::GetIO();
		//io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;  // Enable Keyboard Controls
		//io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;   // Enable Gamepad Controls

		if (ImGui_ImplSDL3_InitForVulkan(window))
		{
      VkPipelineRenderingCreateInfo pipelineRenderingCI = { VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
      {
        pipelineRenderingCI.colorAttachmentCount = 1;
        pipelineRenderingCI.pColorAttachmentFormats = &g_presentImageFormat;
        //pipelineRenderingCI.depthAttachmentFormat = ;
        //pipelineRenderingCI.stencilAttachmentFormat = ;
      }

			ImGui_ImplVulkan_InitInfo vii = {};
			{
				vii.ApiVersion = BH_VK_API_VERSION;
				vii.Instance = g_instance;
				vii.PhysicalDevice = phDevice.device;
				vii.Device = device;
				vii.QueueFamily = phDevice.preferredQueueFamily;
				vii.Queue = renderQueue;
				//vii.DescriptorPool = ;
				vii.DescriptorPoolSize = IMGUI_IMPL_VULKAN_MINIMUM_SAMPLED_IMAGE_POOL_SIZE;
				vii.MinImageCount = BH_NUM_FRAMES_IN_FLIGHT;
				vii.ImageCount = BH_NUM_FRAMES_IN_FLIGHT;
				vii.PipelineInfoMain.PipelineRenderingCreateInfo = pipelineRenderingCI;
				vii.UseDynamicRendering = true; //See also pipelineInfoMain

				//TODO: More optional fields to set up
			}

			if (ImGui_ImplVulkan_Init(&vii))
			{
				//ImGui::StyleColorsDark();
				return true;
			}
		}
		return false;
	}

	void RenderDevice::DestroyImGui()
	{
		ImGui_ImplVulkan_Shutdown();
		ImGui_ImplSDL3_Shutdown();
		ImGui::DestroyContext();
	}

	void RenderDevice::BeginImGuiFrame()
	{
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4( 0.0f, 0.0f, 0.0f, 1.0f));
    
    ImGui_ImplVulkan_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();

    // DEBUG
    bool showdemo = true;
    ImGui::ShowDemoWindow(&showdemo);
	}

	void RenderDevice::EndImGuiFrame()
	{
		ImGui::Render();
		ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), cmdBuffers[frameIdx]);
    
    ImGui::PopStyleColor();
	}
  
  void RenderDevice::ProcessImGuiEvent(SDL_Event* evt)
  {
    ImGui_ImplSDL3_ProcessEvent(evt);
  }

  ////////////////////////////////////////////////////////////////////////////////
	bool RenderDevice::CreateMeshBuffer(bhMesh* mesh)
	{
		VkBufferCreateInfo bci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
		{
			bci.size = mesh->GetVertsSiz() + mesh->GetIndsSiz();
			bci.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
		}
		VmaAllocationCreateInfo aci = {};
		{
			aci.flags =
				VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
				VMA_ALLOCATION_CREATE_HOST_ACCESS_ALLOW_TRANSFER_INSTEAD_BIT |
				VMA_ALLOCATION_CREATE_MAPPED_BIT;
			aci.usage = VMA_MEMORY_USAGE_AUTO;
		}

		MeshMemory* mmem = new MeshMemory();
		if (Chk(vmaCreateBuffer(vmAllocator, &bci, &aci, &(mmem->buffer), &(mmem->allocation), nullptr)))
		{
			void* bufferPtr = nullptr;
			if (Chk(vmaMapMemory(vmAllocator, mmem->allocation, &bufferPtr)))
			{
				memcpy(bufferPtr, mesh->GetVertsData(), mesh->GetVertsSiz());
				memcpy(reinterpret_cast<char*>(bufferPtr) + mesh->GetVertsSiz(), mesh->GetIndsData(), mesh->GetIndsSiz());
				vmaUnmapMemory(vmAllocator, mmem->allocation);
				mesh->GetApiImpl() = mmem;
				return true;
			}
			vmaDestroyBuffer(vmAllocator, mmem->buffer, mmem->allocation);
		}
		return false;
	}

	void RenderDevice::DestroyMeshBuffer(bhMesh* mesh)
	{
		MeshMemory*& mmem = reinterpret_cast<MeshMemory*&>(mesh->GetApiImpl());
		vmaDestroyBuffer(vmAllocator, mmem->buffer, mmem->allocation);
		delete mmem;
		mmem = nullptr;
	}

	bool RenderDevice::CreateShaderDataBuffers()
	{
		VkBufferCreateInfo bci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
		{
			bci.size = sizeof(ShaderData);
			bci.usage = VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
		}
		VmaAllocationCreateInfo aci = {};
		{
			aci.flags =
				VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
				VMA_ALLOCATION_CREATE_HOST_ACCESS_ALLOW_TRANSFER_INSTEAD_BIT |
				VMA_ALLOCATION_CREATE_MAPPED_BIT;
			aci.usage = VMA_MEMORY_USAGE_AUTO;
		}

		for (uint32_t dataBufferIdx = 0; dataBufferIdx < BH_NUM_FRAMES_IN_FLIGHT; ++dataBufferIdx)
		{
			ShaderDataBuffer& sd = shaderDataBuffers[dataBufferIdx];
			if (Chk(vmaCreateBuffer(vmAllocator, &bci, &aci, &(sd.buffer), &(sd.allocation), &(sd.allocationInfo))))
			{
				VkBufferDeviceAddressInfo bdaInfo{ VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO };
				{
					bdaInfo.buffer = sd.buffer;
				}
				sd.deviceAddr = vkGetBufferDeviceAddress(device, &bdaInfo);
			}
		}

		//DEBUG
		return false;
	}

	void RenderDevice::DestroyShaderDataBuffers()
	{
		for (uint32_t dataBufferIdx = 0; dataBufferIdx < BH_NUM_FRAMES_IN_FLIGHT; ++dataBufferIdx)
		{
			ShaderDataBuffer& sd = shaderDataBuffers[dataBufferIdx];
			vmaDestroyBuffer(vmAllocator, sd.buffer, sd.allocation);
		}
	}

	// bool RenderDevice::CreateTextureFromFile(const char* filePath)
	// {
	// 	//See also: VK_EXT_host_image_copy, VK_KHR_unified_image_layouts

	// 	ktxTexture* textureKTX = nullptr;
	// 	if (ktxTexture_CreateFromNamedFile(filePath, ktxTextureCreateFlagBits::KTX_TEXTURE_CREATE_LOAD_IMAGE_DATA_BIT, &textureKTX) != KTX_SUCCESS)
	// 	{
	// 		return false;
	// 	}

	// 	VkImageCreateInfo imgCI{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
	// 	{
	// 		imgCI.imageType = VK_IMAGE_TYPE_2D;
	// 		imgCI.format = ktxTexture_GetVkFormat(textureKTX);
	// 		imgCI.extent = { textureKTX->baseWidth, textureKTX->baseHeight, textureKTX->baseDepth }; SDL_assert(textureKTX->baseDepth == 1);
	// 		imgCI.mipLevels = textureKTX->numLevels;
	// 		imgCI.arrayLayers = textureKTX->numLayers; SDL_assert(textureKTX->numLayers == 1);
	// 		imgCI.samples = VK_SAMPLE_COUNT_1_BIT;
	// 		imgCI.tiling = VK_IMAGE_TILING_OPTIMAL;
	// 		imgCI.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
	// 		imgCI.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	// 	}
	// 	VmaAllocationCreateInfo textureACI;
	// 	{
	// 		textureACI.usage = VMA_MEMORY_USAGE_AUTO;
	// 	}

	// 	Texture newTexture;
	// 	if (!Chk(vmaCreateImage(vmAllocator, &imgCI, &textureACI, &(newTexture.image), &(newTexture.allocation), nullptr)))
	// 	{
	// 		return false;
	// 	}

	// 	VkImageViewCreateInfo imgViewCI{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
	// 	{
	// 		imgViewCI.image = newTexture.image;
	// 		imgViewCI.viewType = VK_IMAGE_VIEW_TYPE_2D;
	// 		imgViewCI.format = imgCI.format;
	// 		{
	// 			imgViewCI.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	// 			imgViewCI.subresourceRange.levelCount = textureKTX->numLevels;
	// 			imgViewCI.subresourceRange.layerCount = textureKTX->numLayers; //SDL_assert(texture->numLayers == 1);
	// 		}
	// 	}
	// 	VkImageView newView = VK_NULL_HANDLE;
	// 	if (!Chk(vkCreateImageView(device, &imgViewCI, nullptr, &newView)))
	// 	{
	// 		return false;
	// 	}

	// 	Buffer imgSrc;
	// 	VkBufferCreateInfo imgSrcCI{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
	// 	{
	// 		imgSrcCI.size = textureKTX->dataSize;
	// 		imgSrcCI.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
	// 	}
	// 	VmaAllocationCreateInfo imgSrcACI;
	// 	{
	// 		imgSrcACI.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
	// 		imgSrcACI.usage = VMA_MEMORY_USAGE_AUTO;
	// 	}
	// 	VmaAllocationInfo allocInfo;
	// 	if (Chk(vmaCreateBuffer(vmAllocator, &imgSrcCI, &imgSrcACI, &(imgSrc.buffer), &(imgSrc.allocation), &allocInfo)))
	// 	{
	// 		return false;
	// 	}
	// 	memcpy(allocInfo.pMappedData, textureKTX->pData, textureKTX->dataSize);

	// 	VkFenceCreateInfo fenceCI{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
	// 	VkFence oneTimeFence{ VK_NULL_HANDLE };
	// 	if (!Chk(vkCreateFence(device, &fenceCI, nullptr, &oneTimeFence)))
	// 	{
	// 		return false;
	// 	}

	// 	VkCommandBuffer oneTimeCB{ VK_NULL_HANDLE };
	// 	VkCommandBufferAllocateInfo oneTimeCbAI{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
	// 	{
	// 		oneTimeCbAI.commandPool = cmdPool;
	// 		oneTimeCbAI.commandBufferCount = 1;
	// 	}
	// 	if (!Chk(vkAllocateCommandBuffers(device, &oneTimeCbAI, &oneTimeCB)))
	// 	{
	// 		return false;
	// 	}

	// 	VkCommandBufferBeginInfo oneTimeCbBI{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
	// 	{
	// 		oneTimeCbBI.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	// 	}
	// 	if (Chk(vkBeginCommandBuffer(oneTimeCB, &oneTimeCbBI)))
	// 	{
	// 		VkImageMemoryBarrier2 barrierTexImage{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
	// 		{
	// 			barrierTexImage.srcStageMask = VK_PIPELINE_STAGE_2_NONE;
	// 			barrierTexImage.srcAccessMask = VK_ACCESS_2_NONE;
	// 			barrierTexImage.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
	// 			barrierTexImage.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
	// 			barrierTexImage.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	// 			barrierTexImage.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
	// 			barrierTexImage.image = newTexture.image;
	// 			{
	// 				barrierTexImage.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	// 				barrierTexImage.subresourceRange.levelCount = textureKTX->numLevels;
	// 				barrierTexImage.subresourceRange.layerCount = textureKTX->numLayers; //SDL_assert(texture->numLayers == 1);
	// 			}
	// 		}
	// 		VkDependencyInfo barrierTexInfo{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
	// 		{
	// 			barrierTexInfo.imageMemoryBarrierCount = 1;
	// 			barrierTexInfo.pImageMemoryBarriers = &barrierTexImage;
	// 		}
	// 		vkCmdPipelineBarrier2(oneTimeCB, &barrierTexInfo);

	// 		std::vector<VkBufferImageCopy> copyRegions(textureKTX->numLevels);
	// 		for (ktx_uint32_t l = 0; l < textureKTX->numLevels; ++l)
	// 		{
	// 			ktx_size_t mipOffset{ 0 };
	// 			KTX_error_code ret = ktxTexture_GetImageOffset(textureKTX, l, 0, 0, &mipOffset);
	// 			VkBufferImageCopy& cr = copyRegions[l];
	// 			{
	// 				cr.bufferOffset = mipOffset;

	// 				cr.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	// 				cr.imageSubresource.mipLevel = l;
	// 				cr.imageSubresource.layerCount = 1;

	// 				cr.imageExtent.width = textureKTX->baseWidth >> l;
	// 				cr.imageExtent.height = textureKTX->baseHeight >> l;
	// 				cr.imageExtent.depth = 1;
	// 			}
	// 		}
	// 		vkCmdCopyBufferToImage(oneTimeCB, imgSrc.buffer, newTexture.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, uint32_t(copyRegions.size()), copyRegions.data());

	// 		VkImageMemoryBarrier2 barrierTexRead{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
	// 		{
	// 			barrierTexRead.srcStageMask = VK_PIPELINE_STAGE_TRANSFER_BIT;
	// 			barrierTexRead.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
	// 			barrierTexRead.dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
	// 			barrierTexRead.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
	// 			barrierTexRead.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
	// 			barrierTexRead.newLayout = VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL;
	// 			barrierTexRead.image = newTexture.image;

	// 			barrierTexRead.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	// 			barrierTexRead.subresourceRange.levelCount = textureKTX->numLevels;
	// 			barrierTexRead.subresourceRange.layerCount = 1;
	// 		}
	// 		barrierTexInfo.pImageMemoryBarriers = &barrierTexRead;
	// 		vkCmdPipelineBarrier2(oneTimeCB, &barrierTexInfo);

	// 		Chk(vkEndCommandBuffer(oneTimeCB));
	// 	}

	// 	VkSubmitInfo oneTimeSI{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
	// 	{
	// 		oneTimeSI.commandBufferCount = 1;
	// 		oneTimeSI.pCommandBuffers = &oneTimeCB;
	// 	}
	// 	Chk(vkQueueSubmit(renderQueue, 1, &oneTimeSI, oneTimeFence));
	// 	Chk(vkWaitForFences(device, 1, &oneTimeFence, VK_TRUE, UINT64_MAX));

	// 	VkSamplerCreateInfo samplerCI{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
	// 	{
	// 		samplerCI.magFilter = VK_FILTER_LINEAR;
	// 		samplerCI.minFilter = VK_FILTER_LINEAR;
	// 		samplerCI.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
	// 		samplerCI.anisotropyEnable = VK_TRUE;
	// 		samplerCI.maxAnisotropy = 8.0f;
	// 		samplerCI.maxLod = float(textureKTX->numLevels);
	// 	}
	// 	VkSampler newSampler{ VK_NULL_HANDLE };
	// 	Chk(vkCreateSampler(device, &samplerCI, nullptr, &newSampler));

	// 	ktxTexture_Destroy(textureKTX);

	// 	g_textureDescriptors.push_back({ newSampler, newView ,VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL });

	// 	g_textures.push_back(newTexture);
	// 	return true;
	// }

	bool RenderDevice::SetupDescriptors(const VkDescriptorSetLayout& dsl)
	{
		//VkDescriptorSetLayoutBindingFlagsCreateInfo descBindingFlagsCI{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO };
		//{
		//	descBindingFlagsCI.bindingCount = 1;
		//	descBindingFlagsCI.pBindingFlags = &descBindFlags;
		//}

		//uint32_t variableDescCount{ static_cast<uint32_t>(g_textures.size()) };
		uint32_t variableDescCount{ 2 };
		VkDescriptorSetVariableDescriptorCountAllocateInfo variableDescCountAI{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_VARIABLE_DESCRIPTOR_COUNT_ALLOCATE_INFO_EXT };
		{
			variableDescCountAI.descriptorSetCount = 1;
			variableDescCountAI.pDescriptorCounts = &variableDescCount;
		}
		VkDescriptorSetAllocateInfo texDescSetAlloc{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
		{
			texDescSetAlloc.pNext = &variableDescCountAI;
			texDescSetAlloc.descriptorPool = descPool;
			texDescSetAlloc.descriptorSetCount = 1;
			texDescSetAlloc.pSetLayouts = &dsl;
		};
		VkDescriptorSet descriptorSetTex{ VK_NULL_HANDLE };
		if (!Chk(vkAllocateDescriptorSets(device, &texDescSetAlloc, &descriptorSetTex)))
		{
			return false;
		}

		VkWriteDescriptorSet writeDescSet{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
		{
			writeDescSet.dstSet = descriptorSetTex;
			writeDescSet.dstBinding = 0;
			writeDescSet.descriptorCount = uint32_t(g_textureDescriptors.size());
			writeDescSet.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			writeDescSet.pImageInfo = g_textureDescriptors.data();
		}
		vkUpdateDescriptorSets(device, 1, &writeDescSet, 0, nullptr);
		return true;
	}

	VkShaderModule RenderDevice::CreateShaderModule(const char* filePath) const
	{
		bhUtil::FileData fData = bhUtil::ReadFile(filePath, true);
		if (!fData.IsValid()) return VK_NULL_HANDLE;

		if (fData.length % sizeof(*VkShaderModuleCreateInfo::pCode)) return VK_NULL_HANDLE; // SPIR-V requirement: VkShaderModuleCreateInfo::pCode is uint32_t*

		VkShaderModuleCreateInfo smCI{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
		{
			smCI.codeSize = fData.length;
			smCI.pCode = static_cast<uint32_t*>(fData.data);
		}

		VkShaderModule shaderModule{ VK_NULL_HANDLE };
		if (!Chk(vkCreateShaderModule(device, &smCI, nullptr, &shaderModule)))
		{
			return shaderModule;
		}
		return VK_NULL_HANDLE;
	}

	VkDescriptorSetLayout RenderDevice::CreateDescriptorSetLayout(const VkDescriptorSetLayoutCreateInfo& dslCI) const
	{
		VkDescriptorSetLayout layout{ VK_NULL_HANDLE };
		if (Chk(vkCreateDescriptorSetLayout(device, &dslCI, nullptr, &layout)))
		{
			return layout;
		}
		return VK_NULL_HANDLE;
	}

	void RenderDevice::DestroyDescriptorSetLayout(VkDescriptorSetLayout& dsl) const
	{
		vkDestroyDescriptorSetLayout(device, dsl, nullptr);
		dsl = VK_NULL_HANDLE;
	}

	VkPipelineLayout RenderDevice::CreatePipelineLayout(const VkPipelineLayoutCreateInfo& plCI) const
	{
		VkPipelineLayout layout{ VK_NULL_HANDLE };
		if (Chk(vkCreatePipelineLayout(device, &plCI, nullptr, &layout)))
		{
			return layout;
		}
		return VK_NULL_HANDLE;
	}

	void RenderDevice::DestroyPipelineLayout(VkPipelineLayout& pll) const
	{
		vkDestroyPipelineLayout(device, pll, nullptr);
		pll = VK_NULL_HANDLE;
	}

	VkPipeline RenderDevice::CreatePipeline(const VkGraphicsPipelineCreateInfo& gpCI) const
	{
		VkPipeline pipeline{ VK_NULL_HANDLE };
		if (Chk(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &gpCI, nullptr, &pipeline)))
		{
			return pipeline;
		}
		return VK_NULL_HANDLE;
	}

	void RenderDevice::DestroyPipeline(VkPipeline& pl) const
	{
		vkDestroyPipeline(device, pl, nullptr);
		pl = VK_NULL_HANDLE;
	}
}

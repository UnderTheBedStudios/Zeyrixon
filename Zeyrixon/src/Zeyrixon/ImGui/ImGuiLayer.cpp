#include <pch.h>
#include <Zeyrixon/ImGui/ImGuiLayer.h>

#include <imgui.h>
#include <imgui_internal.h>

#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_opengl3.h>

#include <Zeyrixon/Core/Application.h>
#include <Zeyrixon/Embedded/EmbeddedResources.h>

#include <GLFW/glfw3.h>
#include <glad/glad.h>

namespace Zeyrixon {

	ImGuiLayer::ImGuiLayer()
		: Layer("ImGuiLayer")
	{
	}

	void ImGuiLayer::OnAttach()
	{
		IMGUI_CHECKVERSION();
		ImGui::CreateContext();
		ImGuiIO& io = ImGui::GetIO(); (void)io;
		io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
		io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
		io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;

		ImGuiStyle& style = ImGui::GetStyle();
		if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
		{
			style.WindowRounding = 0.0f;
			style.Colors[ImGuiCol_WindowBg].w = 1.0f;
		}

		SetDarkThemeColors();

		Application& app = Application::Get();
		GLFWwindow* window = static_cast<GLFWwindow*>(static_cast<GLFWwindow*>(app.GetWindow()->GetNativeWindow()));

		ImGui_ImplGlfw_InitForOpenGL(window, true);
		ImGui_ImplOpenGL3_Init("#version 410");

		static const ImWchar iconRanges[] = { 0xE000, 0xF8FF, 0xF0000, 0xFFFFD, 0 };

		ImFontConfig baseConfig;
		baseConfig.SizePixels = 12.f;
		io.Fonts->AddFontDefault(&baseConfig);

		ImFontConfig iconConfig;
		iconConfig.MergeMode = true;
		iconConfig.PixelSnapH = true;
		iconConfig.GlyphMinAdvanceX = 16.0f;

		// The font is compiled into the binary (tools/EmbedResources.py), so nothing has to be shipped next to the exe.
		io.Fonts->AddFontFromMemoryCompressedTTF(Embedded::NerdFont_compressed_data,
			static_cast<int>(Embedded::NerdFont_compressed_size), 16.0f, &iconConfig, iconRanges);
	}

	void ImGuiLayer::OnDetach()
	{
		ImGui_ImplOpenGL3_Shutdown();
		ImGui_ImplGlfw_Shutdown();
		ImGui::DestroyContext();
	}

	void ImGuiLayer::OnEvent(Event& e)
	{
		if (m_BlockEvents)
		{
			ImGuiIO& io = ImGui::GetIO();
			e.Handled |= e.IsInCategory(EventCategoryMouse) & io.WantCaptureMouse;
			e.Handled |= e.IsInCategory(EventCategoryKeyboard) & io.WantCaptureKeyboard;
		}
	}

	void ImGuiLayer::Begin()
	{
		ImGui_ImplOpenGL3_NewFrame();
		ImGui::NewFrame();
	}

	void ImGuiLayer::PlatformBegin()
	{
		// GLFW window queries and input polling belong to the main thread.
		ImGui_ImplGlfw_NewFrame();
	}

	void ImGuiLayer::End()
	{
		ImGuiIO& io = ImGui::GetIO();
		Application& app = Application::Get();
		io.DisplaySize = ImVec2((float)app.GetWindow()->GetWidth(), (float)app.GetWindow()->GetHeight());

		ImGui::Render();
		ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

	}

	void ImGuiLayer::UpdatePlatformWindows()
	{
		if (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
		{
			// GLFW's viewport creation makes the new viewport context current. Preserve
			// the main thread's context state so a shared context is never left current
			// here when the render thread takes ownership of the main window context.
			GLFWwindow* backup_current_context = glfwGetCurrentContext();
			ImGui::UpdatePlatformWindows();
			glfwMakeContextCurrent(backup_current_context);
		}
	}

	void ImGuiLayer::RenderPlatformWindows()
	{
		if (!(ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable))
			return;

		GLFWwindow* backup_current_context = glfwGetCurrentContext();
		ImGui::RenderPlatformWindowsDefault();
		glfwMakeContextCurrent(backup_current_context);
	}

	void ImGuiLayer::SetDarkThemeColors()
	{
		ImGui::StyleColorsDark();
		m_CurrentTheme = Dark;

		auto& style = ImGui::GetStyle();
		style.FrameRounding = 3.0f;
		style.GrabRounding = 3.0f;
		style.TabRounding = 3.0f;
		style.FrameBorderSize = 1.0f;
		style.WindowBorderSize = 1.0f;
		auto& colors = ImGui::GetStyle().Colors;
		colors[ImGuiCol_WindowBg] = ImVec4(0.145f, 0.145f, 0.145f, 0.78f);
		colors[ImGuiCol_ChildBg] = ImVec4(0.145f, 0.145f, 0.145f, 0.78f);
		colors[ImGuiCol_PopupBg] = ImVec4(0.16f, 0.16f, 0.16f, 1.0f);
		colors[ImGuiCol_Border] = ImVec4(0.30f, 0.30f, 0.30f, 1.0f);
		colors[ImGuiCol_Text] = ImVec4(0.92f, 0.92f, 0.92f, 1.0f);
		colors[ImGuiCol_TextDisabled] = ImVec4(0.58f, 0.58f, 0.58f, 1.0f);
		colors[ImGuiCol_TextLink] = ImVec4(0.68f, 0.78f, 0.90f, 1.0f);
		colors[ImGuiCol_TitleBg] = ImVec4(0.18f, 0.18f, 0.18f, 1.0f);
		colors[ImGuiCol_TitleBgActive] = ImVec4(0.22f, 0.22f, 0.22f, 1.0f);
		colors[ImGuiCol_TitleBgCollapsed] = ImVec4(0.16f, 0.16f, 0.16f, 1.0f);
		colors[ImGuiCol_Button] = ImVec4(0.30f, 0.30f, 0.30f, 1.0f);
		colors[ImGuiCol_ButtonHovered] = ImVec4(0.42f, 0.42f, 0.42f, 1.0f);
		colors[ImGuiCol_ButtonActive] = ImVec4(0.24f, 0.24f, 0.24f, 1.0f);
		colors[ImGuiCol_FrameBg] = ImVec4(0.20f, 0.20f, 0.20f, 1.0f);
		colors[ImGuiCol_FrameBgHovered] = ImVec4(0.29f, 0.29f, 0.29f, 1.0f);
		colors[ImGuiCol_FrameBgActive] = ImVec4(0.25f, 0.25f, 0.25f, 1.0f);
		colors[ImGuiCol_Header] = ImVec4(0.27f, 0.27f, 0.27f, 1.0f);
		colors[ImGuiCol_HeaderHovered] = ImVec4(0.38f, 0.38f, 0.38f, 1.0f);
		colors[ImGuiCol_HeaderActive] = ImVec4(0.33f, 0.33f, 0.33f, 1.0f);
		colors[ImGuiCol_Tab] = ImVec4(0.22f, 0.22f, 0.22f, 1.0f);
		colors[ImGuiCol_TabHovered] = ImVec4(0.42f, 0.42f, 0.42f, 1.0f);
		colors[ImGuiCol_TabSelected] = ImVec4(0.32f, 0.32f, 0.32f, 1.0f);
		colors[ImGuiCol_TabSelectedOverline] = ImVec4(0.63f, 0.63f, 0.63f, 1.0f);
		colors[ImGuiCol_TabUnfocused] = ImVec4(0.18f, 0.18f, 0.18f, 1.0f);
		colors[ImGuiCol_TabUnfocusedActive] = ImVec4(0.26f, 0.26f, 0.26f, 1.0f);
		colors[ImGuiCol_CheckMark] = ImVec4(0.88f, 0.88f, 0.88f, 1.0f);
		if (m_Nostalgia) ApplyNostalgiaStyle();
	}

	void ImGuiLayer::SetLightThemeColors()
	{
		ImGui::StyleColorsLight();
		m_CurrentTheme = Light;

		auto& style = ImGui::GetStyle();
		style.FrameRounding = 3.0f;
		style.GrabRounding = 3.0f;
		style.TabRounding = 3.0f;
		style.FrameBorderSize = 1.0f;
		style.WindowBorderSize = 1.0f;
		auto& colors = ImGui::GetStyle().Colors;
		colors[ImGuiCol_WindowBg] = ImVec4(0.91f, 0.91f, 0.91f, 0.78f);
		colors[ImGuiCol_ChildBg] = ImVec4(0.94f, 0.94f, 0.94f, 0.78f);
		colors[ImGuiCol_PopupBg] = ImVec4(0.96f, 0.96f, 0.96f, 1.0f);
		colors[ImGuiCol_Border] = ImVec4(0.58f, 0.61f, 0.64f, 1.0f);
		colors[ImGuiCol_Text] = ImVec4(0.12f, 0.12f, 0.12f, 1.0f);
		colors[ImGuiCol_TextDisabled] = ImVec4(0.43f, 0.43f, 0.43f, 1.0f);
		colors[ImGuiCol_TextLink] = ImVec4(0.08f, 0.32f, 0.56f, 1.0f);
		colors[ImGuiCol_TitleBg] = ImVec4(0.78f, 0.79f, 0.80f, 1.0f);
		colors[ImGuiCol_TitleBgActive] = ImVec4(0.84f, 0.85f, 0.86f, 1.0f);
		colors[ImGuiCol_TitleBgCollapsed] = ImVec4(0.78f, 0.79f, 0.80f, 1.0f);
		colors[ImGuiCol_Button] = ImVec4(0.67f, 0.69f, 0.71f, 1.0f);
		colors[ImGuiCol_ButtonHovered] = ImVec4(0.76f, 0.80f, 0.84f, 1.0f);
		colors[ImGuiCol_ButtonActive] = ImVec4(0.58f, 0.64f, 0.70f, 1.0f);
		colors[ImGuiCol_FrameBg] = ImVec4(0.78f, 0.79f, 0.80f, 1.0f);
		colors[ImGuiCol_FrameBgHovered] = ImVec4(0.83f, 0.86f, 0.89f, 1.0f);
		colors[ImGuiCol_FrameBgActive] = ImVec4(0.72f, 0.77f, 0.82f, 1.0f);
		colors[ImGuiCol_Header] = ImVec4(0.72f, 0.74f, 0.76f, 1.0f);
		colors[ImGuiCol_HeaderHovered] = ImVec4(0.78f, 0.82f, 0.86f, 1.0f);
		colors[ImGuiCol_HeaderActive] = ImVec4(0.66f, 0.72f, 0.78f, 1.0f);
		colors[ImGuiCol_Tab] = ImVec4(0.73f, 0.75f, 0.77f, 1.0f);
		colors[ImGuiCol_TabHovered] = ImVec4(0.84f, 0.87f, 0.90f, 1.0f);
		colors[ImGuiCol_TabSelected] = ImVec4(0.92f, 0.93f, 0.94f, 1.0f);
		colors[ImGuiCol_TabSelectedOverline] = ImVec4(0.28f, 0.54f, 0.78f, 1.0f);
		colors[ImGuiCol_TabUnfocused] = ImVec4(0.78f, 0.79f, 0.80f, 1.0f);
		colors[ImGuiCol_TabUnfocusedActive] = ImVec4(0.86f, 0.87f, 0.88f, 1.0f);
		colors[ImGuiCol_CheckMark] = ImVec4(0.20f, 0.48f, 0.76f, 1.0f);
		colors[ImGuiCol_SliderGrab] = ImVec4(0.46f, 0.62f, 0.77f, 1.0f);
		colors[ImGuiCol_SliderGrabActive] = ImVec4(0.24f, 0.48f, 0.72f, 1.0f);
		if (m_Nostalgia) ApplyNostalgiaStyle();
	}

	void ImGuiLayer::ApplyNostalgiaStyle()
	{
		// Keep each theme's color palette and give its controls the raised, beveled
		// proportions common to desktop software from the early 2000s.
		auto& style = ImGui::GetStyle();
		style.WindowRounding = 4.0f;
		style.ChildRounding = 3.0f;
		style.FrameRounding = 4.0f;
		style.PopupRounding = 4.0f;
		style.ScrollbarRounding = 6.0f;
		style.GrabRounding = 4.0f;
		style.TabRounding = 4.0f;
		style.WindowBorderSize = 1.0f;
		style.ChildBorderSize = 1.0f;
		style.PopupBorderSize = 1.0f;
		style.FrameBorderSize = 1.0f;
		style.TabBorderSize = 1.0f;
		style.FramePadding = ImVec2(7.0f, 4.0f);
		style.ItemSpacing = ImVec2(8.0f, 6.0f);
		style.WindowPadding = ImVec2(8.0f, 8.0f);
	}

	void ImGuiLayer::SetNostalgiaMode(bool enabled)
	{
		m_Nostalgia = enabled;
		if (enabled)
		{
			ApplyNostalgiaStyle();
			return;
		}
		if (!enabled)
		{
			// Restore ImGui's normal geometry while keeping the selected theme's colors.
			ImGuiStyle& style = ImGui::GetStyle();
			ImVec4 colors[ImGuiCol_COUNT];
			memcpy(colors, style.Colors, sizeof(colors));
			style = ImGuiStyle();
			memcpy(style.Colors, colors, sizeof(colors));
			switch (m_CurrentTheme)
			{
			case Dark: SetDarkThemeColors(); break;
			case Light: SetLightThemeColors(); break;
			case ImGuiClassic: SetClassicImGuiThemeColors(); break;
			case ImGuiDark: SetImGuiDarkThemeColors(); break;
			case ImGuiLight: SetImGuiLightThemeColors(); break;
			}
			return;
		}
	}

	void ImGuiLayer::SetClassicImGuiThemeColors()
	{
		ImGui::StyleColorsClassic();
		m_CurrentTheme = ImGuiClassic;
		if (m_Nostalgia) ApplyNostalgiaStyle();
	}

	void ImGuiLayer::SetImGuiDarkThemeColors()
	{
		ImGui::StyleColorsDark();
		m_CurrentTheme = ImGuiDark;
		if (m_Nostalgia) ApplyNostalgiaStyle();
	}

	void ImGuiLayer::SetImGuiLightThemeColors()
	{
		ImGui::StyleColorsLight();
		m_CurrentTheme = ImGuiLight;
		if (m_Nostalgia) ApplyNostalgiaStyle();
	}

	uint32_t ImGuiLayer::GetActiveWidgetID() const
	{
		return GImGui->ActiveId;
	}
}
